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
#include "bsp_time.h"
#include "bsp_ws2812.h"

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

  /* 1) 灯带先起来，并且逐颗自检一遍 */
  bsp_ws2812_init();
  bsp_ws2812_selftest();

  /* 2) 音频（当前是空实现，只打日志）*/
  bsp_audio_init();

  /* 3) 传感器：探活 + 配量程 + 静止标定陀螺零偏（这 1 秒别动板子）*/
  g_mpu_init_rc = bsp_mpu6050_init();
  if (g_mpu_init_rc == 0u)
  {
    BSP_LOGW(TAG, "keep the board STILL for %d ms, calibrating gyro ...",
             IMU_CALIB_MS);
    bsp_mpu6050_calibrate(IMU_CALIB_MS);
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
