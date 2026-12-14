/**
  ******************************************************************************
  * @file    app_sword.c
  * @brief   顶层编排实现（ESP32 版）
  *
  *  两个步进函数的职责边界：
  *
  *    app_sword_imu_step()    跑在 imu_task（core 1，200Hz）
  *        -> app_imu_update()      读传感器 + 姿态解算
  *        -> app_gesture_update()  三招判定，命中就 push 事件
  *
  *    app_sword_light_step()  跑在 led_task（core 1，60Hz）
  *        -> 消费事件队列          动作 -> 光效 + 音效
  *        -> app_light_tick()      渲染并推 RMT
  *
  *  为什么事件队列的 pop 放在 led 任务里而不是单独开一个：
  *  app_light 的状态（s_start / s_need_render）只能被一个任务改。
  *  如果"播灯效"和"渲染"分在两个任务，就得加锁；合成一个任务就天然没有竞态。
  *  代价是动作到出光最多延迟一个渲染周期（16ms），人眼完全看不出。
  *
  *  ⚠️ app_event 是**无锁单生产者单消费者**环形缓冲，
  *     前提是 push 和 pop 在同一个核上。当前两个任务都钉在 core 1，成立。
  *     如果以后把 imu_task 挪到 core 0，必须先把 app_event 换成 xQueue。
  ******************************************************************************
  */

#include "app_sword.h"
#include "app_event.h"
#include "app_gesture.h"
#include "app_imu.h"
#include "app_light.h"

#include "bsp_audio.h"
#include "bsp_config.h"
#include "bsp_log.h"
#include "bsp_mpu6050.h"
#include "bsp_storage.h"
#include "bsp_time.h"
#include "bsp_ws2812.h"

#include <math.h>

static const char *TAG = "sword";

uint8_t  g_mpu_init_rc      = 0;
uint8_t  g_gesture_count    = 0;
uint8_t  g_last_gesture_id  = GEST_NONE;
int8_t   g_last_gesture_dir = 0;
uint32_t g_sword_tick_count = 0;

float g_peak_thrust = 0.0f;
float g_peak_cloud  = 0.0f;
float g_peak_lift   = 0.0f;

/* -------------------------------------------------------------------------- */

/* 传感器初始化失败时亮红灯，肉眼立刻能看出是传感器挂了还是灯带挂了 */
static void indicate_fault(void)
{
  bsp_ws2812_fill(255, 0, 0);
  (void)bsp_ws2812_commit();
}

#if (IMU_CALIB_LED_HINT)
/* 标定期间的灯语 —— 不看串口也知道现在什么状态 */
static void led_hint(uint8_t r, uint8_t g, uint8_t b)
{
  bsp_ws2812_fill(r, g, b);
  (void)bsp_ws2812_commit();
}

static void led_hint_blink(uint8_t r, uint8_t g, uint8_t b, uint8_t times)
{
  uint8_t i;

  for (i = 0; i < times; i++)
  {
    led_hint(r, g, b);
    bsp_time_delay_ms(150);
    led_hint(0, 0, 0);
    bsp_time_delay_ms(150);
  }
}
#endif

/* 一个动作触发了：出光效 + 出音效 */
static void on_gesture(const gest_event_t *ev, uint32_t now_ms)
{
  switch (ev->id)
  {
    case GEST_THRUST:
      app_light_play(FX_THRUST, 0, now_ms);
      bsp_audio_play_track(SFX_TRACK_THRUST);
      break;

    case GEST_CLOUD:
      app_light_play(FX_CLOUD, ev->dir, now_ms);
      bsp_audio_play_track(SFX_TRACK_CLOUD);
      break;

    case GEST_LIFT:
      app_light_play(FX_LIFT, 0, now_ms);
      bsp_audio_play_track(SFX_TRACK_LIFT);
      break;

    default:
      break;
  }

  g_last_gesture_id  = ev->id;
  g_last_gesture_dir = ev->dir;
  g_gesture_count++;

  BSP_LOGI(TAG, "gesture %s (dir=%d, #%u)",
           (ev->id == GEST_THRUST) ? "THRUST" :
           (ev->id == GEST_CLOUD)  ? "CLOUD"  :
           (ev->id == GEST_LIFT)   ? "LIFT"   : "?",
           ev->dir, (unsigned)g_gesture_count);
}

/* -------------------------------------------------------------------------- */

void app_init(void)
{
  uint32_t now;

  BSP_LOGI(TAG, "======== 青莲剑宗·光剑 / ESP32-S3 ========");

  /* 0) 存储最先起来 —— 后面 IMU 要从里面读陀螺零偏和剑身轴向 */
  {
    uint8_t            storage_rc;
    bsp_storage_info_t si;

    storage_rc = bsp_storage_init();

    if (storage_rc == BSP_STORAGE_ERR)
    {
      BSP_LOGE(TAG, "storage: NVS unavailable -- calibration will NOT persist");
    }
    else
    {
      bsp_storage_get_info(&si);
      BSP_LOGI(TAG, "storage: kv %u/%u KB, assets %s %u/%u KB",
               (unsigned)(si.kv_used_bytes / 1024u),
               (unsigned)(si.kv_total_bytes / 1024u),
               (si.asset_ready != 0u) ? "ready" : "NOT-AVAILABLE",
               (unsigned)(si.asset_used_bytes / 1024u),
               (unsigned)(si.asset_total_bytes / 1024u));
    }
  }

  /* 1) 灯带先起来，并且逐颗自检一遍 */
  bsp_ws2812_init();

#if WS2812_PROBE3_ENABLE
  /* 台架测试模式：只点三颗（首/中/尾），然后停在这里，后面什么都不跑 ——
   * 不读 IMU、不标定、不跑灯效。测完把 WS2812_PROBE3_ENABLE 改回 0 重新烧。 */
  bsp_ws2812_probe_three();
  BSP_LOGI(TAG, "PROBE3 mode: only first / middle / last LED are lit; "
                "IMU, calibration and light effects are skipped.");
  for (;;)
  {
    bsp_time_delay_ms(1000);
  }
#elif WS2812_PROBE_FLOW_ENABLE
  /* 台架测试模式：流水灯自检 —— 光点带尾迹跑完整条灯带，每圈换色（红→绿→蓝）。
   * 同样停在原地，不读 IMU、不标定、不跑灯效。 */
  {
    uint32_t step = 0;

    BSP_LOGI(TAG, "PROBE FLOW mode: flowing-light self-test on %u LEDs "
                  "(tail %u, %u ms/step, red->green->blue)",
             (unsigned)WS2812_LED_NUM,
             (unsigned)WS2812_PROBE_FLOW_TAIL,
             (unsigned)WS2812_PROBE_FLOW_STEP_MS);

    for (;;)
    {
      (void)bsp_ws2812_probe_flow_step(step);
      step++;
      bsp_time_delay_ms(WS2812_PROBE_FLOW_STEP_MS);
    }
  }
#else
  bsp_ws2812_selftest();
#endif

  /* 2) 音频（当前是空实现，只打日志）*/
  bsp_audio_init();

  /* 3) 传感器：探活 + 配量程 + 静止标定陀螺零偏。
   *    标定内部会做「动没动」检测并自动重试，所以这里只报结果。
   *
   *    灯语（不看串口也能判断状态）：
   *      红常亮   = 正在标定，别动
   *      绿       = 标定成功
   *      黄       = 没测成，用了上次存的值
   *      红闪 3 次 = 彻底失败（零偏置 0） */
  g_mpu_init_rc = bsp_mpu6050_init();
  if (g_mpu_init_rc == 0u)
  {
    uint8_t calib;

#if (IMU_FACTORY_CALIB_SKIP_BOOT)
    /* ---- 商品模式：已经出厂标定过，玩家零操作 ---- */
    if (bsp_mpu6050_calibration_complete() != 0u)
    {
      (void)bsp_mpu6050_bias_load();          /* 轴向在 init 里已经加载 */
      g_mpu_calib_result = BSP_MPU_CALIB_STORED;

      BSP_LOGI(TAG, "factory calibration OK -- boot calibration skipped "
                    "(the player does nothing)");

#if (IMU_CALIB_LED_HINT)
      led_hint(0, 255, 0);                    /* 绿 = 可直接用 */
      bsp_time_delay_ms(150);
#endif
    }
    else
#endif
    {
      /* ---- 没标定过：走标定流程（工厂产线 / 开发板首次上电）---- */
#if (IMU_CALIB_LED_HINT)
      led_hint(255, 0, 0);            /* 红 = 标定中 */
#endif

      calib = bsp_mpu6050_calibrate(IMU_CALIB_MS);

      switch (calib)
      {
        case BSP_MPU_CALIB_FRESH:
          BSP_LOGI(TAG, "gyro bias: FRESH  (measured this boot, %u attempt(s))",
                   (unsigned)g_mpu_calib_attempts);
#if (IMU_CALIB_LED_HINT)
          led_hint(0, 255, 0);        /* 绿 = 成功 */
          bsp_time_delay_ms(400);
#endif
          break;

        case BSP_MPU_CALIB_STORED:
          /* 大概率是上电时板子没放稳 —— 不影响使用，但精度会差一点 */
          BSP_LOGW(TAG, "gyro bias: STORED (could not measure, using saved value "
                        "from a previous boot) -- put the sword down and reboot "
                        "if gestures look odd");
#if (IMU_CALIB_LED_HINT)
          led_hint(255, 180, 0);      /* 黄 = 用的旧值 */
          bsp_time_delay_ms(400);
#endif
          break;

        default:
          BSP_LOGE(TAG, "gyro bias: NONE   (no measurement, no saved value)");
#if (IMU_CALIB_LED_HINT)
          led_hint_blink(255, 0, 0, 3);   /* 红闪 = 彻底失败 */
#endif
          break;
      }
    }
  }
  else
  {
    BSP_LOGE(TAG, "MPU6050 init failed, rc=%u -- gestures disabled",
             (unsigned)g_mpu_init_rc);
    indicate_fault();
  }

  /* 4) 算法层就绪 */
  app_imu_init();
  app_event_init();

  /* 如果 NVS 里存过实测的剑身轴向，覆盖掉编译期常数。
   * 放在 app_imu_init() 之后改 g_imu.Lhat —— 那边会先用 SWORD_AXIS_* 归一化一次，
   * 这里再改，就不用动 app_imu.c（它要保持和 ARM 版逐字节一致）。 */
  if (bsp_sword_axis_valid)
  {
    float d;
    float deg;

    g_imu.Lhat[0] = bsp_sword_axis[0];
    g_imu.Lhat[1] = bsp_sword_axis[1];
    g_imu.Lhat[2] = bsp_sword_axis[2];

    /* 报一下和编译期常数的夹角 —— 这个角度就是你 IMU 焊歪了多少度 */
    d = SWORD_AXIS_X * bsp_sword_axis[0]
      + SWORD_AXIS_Y * bsp_sword_axis[1]
      + SWORD_AXIS_Z * bsp_sword_axis[2];
    if (d > 1.0f)  { d = 1.0f; }
    if (d < -1.0f) { d = -1.0f; }
    deg = acosf(d) * 57.29578f;

    BSP_LOGI(TAG, "sword axis: MEASURED (%.3f, %.3f, %.3f), "
                  "mounting error %.1f deg",
             bsp_sword_axis[0], bsp_sword_axis[1], bsp_sword_axis[2], deg);
  }
  else
  {
    BSP_LOGI(TAG, "sword axis: compile-time (%.1f, %.1f, %.1f) -- "
                  "hang the sword vertically during calibration to measure it",
             SWORD_AXIS_X, SWORD_AXIS_Y, SWORD_AXIS_Z);
  }

  now = bsp_time_ms();
  app_gesture_init(now);        /* 内部会把 0.8s 防误触静默期算进去 */
  app_light_init();
  app_light_tick(now);          /* 先出一帧待机呼吸，别让剑黑着 */
  app_sword_clear_peaks();

#if (SFX_TRACK_BOOT != 0)
  if (g_mpu_init_rc == 0u)
  {
    bsp_audio_play_track(SFX_TRACK_BOOT);
  }
#endif

  BSP_LOGI(TAG, "init done, %u ms", (unsigned)bsp_time_ms());
}

/* -------------------------------------------------------------------------- */

void app_sword_clear_peaks(void)
{
  g_peak_thrust = 0.0f;
  g_peak_cloud  = 0.0f;
  g_peak_lift   = 0.0f;
}

/* -------------------------------------------------------------------------- */

void app_sword_imu_step(uint32_t now_ms)
{
  g_sword_tick_count++;

  app_imu_update();

  /* 峰值统计要在判定之前/之后都可以 —— 这里在判定之后取，
   * 因为判定会重置 g_gest_feat_*，先判定再统计拿到的是本拍最终值。 */
  app_gesture_update(now_ms);

  if (g_gest_feat_thrust > g_peak_thrust) { g_peak_thrust = g_gest_feat_thrust; }
  if (g_gest_feat_cloud  > g_peak_cloud)  { g_peak_cloud  = g_gest_feat_cloud;  }
  if (g_gest_feat_lift   > g_peak_lift)   { g_peak_lift   = g_gest_feat_lift;   }
}

/* -------------------------------------------------------------------------- */

void app_sword_light_step(uint32_t now_ms)
{
  gest_event_t ev;

  /* 事件消费：识别与执行解耦 */
  while (app_event_pop(&ev) != 0u)
  {
    on_gesture(&ev, now_ms);
  }

  /* 灯效渲染：内部限流 FX_RENDER_PERIOD_MS */
  app_light_tick(now_ms);
}
