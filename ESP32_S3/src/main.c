/**
 * @file    main.c
 * @brief   青莲剑宗·光剑 —— ESP32-S3 入口
 *
 * 这一层是**平台层**，负责三件只有 ESP32 才关心的事：
 *   1. 起 FreeRTOS 任务（周期、优先级、绑哪个核；屏幕是可选的低优先级任务）
 *   2. 把 esp_timer 的时间喂给 app 层的步进函数
 *   3. 周期性把调试量打到串口（替代 ARM 版的 Keil Watch）
 *
 * 业务逻辑一行都不在这里 —— 全在 app/ 下。
 * 想改采样率/帧率/任务优先级，只改这个文件的宏。
 *
 * ---- 为什么周期任务都钉在 core 1 ----
 * ESP32-S3 是双核，core 0（PRO_CPU）默认被 WiFi/BT 协议栈和系统任务占用。
 * 把 200Hz 的 IMU 采样和 60fps 的灯效都放到 core 1（APP_CPU），
 * 以后开了 WiFi 也不会因为射频中断把采样节拍打乱。
 * 可选的 TFT 轮播任务优先级 2，也放 core 1；它不碰 app_event 队列。
 *
 * ---- IMU / LED 两个任务必须同核的原因 ----
 * app_event 是无锁单生产者单消费者环形缓冲（volatile 而已，没有内存屏障）。
 * 同核时天然顺序执行；一旦跨核，Xtensa 可能乱序，必须换 xQueue。
 */

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"

#include "app_gesture.h"
#include "app_imu.h"
#include "app_sword.h"
#include "bsp_config.h"
#if (TFT_DEMO_ENABLE) || (TFT_SLIDESHOW_ENABLE)
#include "bsp_tft.h"
#endif
#include "bsp_time.h"

static const char *TAG = "main";

/* ---------------- 任务参数（要调就改这里）---------------- */
#define APP_CORE              1       /* 0 = PRO_CPU, 1 = APP_CPU */
#define IMU_TASK_STACK        4096
#define IMU_TASK_PRIO         10      /* 比灯效高：采样节拍不能丢 */
#define LED_TASK_STACK        4096
#define LED_TASK_PRIO         5
#define TFT_TASK_STACK        4096
#define TFT_TASK_PRIO         2       /* 低于 IMU(10)/LED(5)，只在它们阻塞时跑 */

/* -------------------------------------------------------------------------- */

#if !(TFT_DEMO_ENABLE)

/**
 * 传感器MPU6050 任务：200Hz
 *
 * 用 vTaskDelayUntil 而不是 vTaskDelay —— 后者会让周期一点点漂，
 * 因为「做完再睡 5ms」的实际周期 = 耗时 + 5ms。
 * 前置条件：CONFIG_FREERTOS_HZ = 1000（1 tick = 1ms），见 sdkconfig.defaults。
 */
static void imu_task(void *arg)
{
  TickType_t last = xTaskGetTickCount();

  (void)arg;

  for (;;)
  {
    app_sword_imu_step(bsp_time_ms());
    vTaskDelayUntil(&last, pdMS_TO_TICKS(IMU_PERIOD_MS));
  }
}

/**
 * 灯效任务：约 60fps
 *
 * 同时负责消费事件队列（动作 -> 光效 + 音效），
 * 所以 app_light 的所有状态只被这一个任务碰，天然无竞态。
 */
static void led_task(void *arg)
{
  TickType_t last = xTaskGetTickCount();
  uint32_t   n = 0;

  (void)arg;

  for (;;)
  {
    app_sword_light_step(bsp_time_ms());

#if TUNE_LOG_ENABLE
    /* 每 TUNE_LOG_PERIOD_MS 打一行关键量，调阈值就看这个，
     * 不用再像 ARM 版那样进调试器盯 Watch 窗口。 */
    if (++n >= (TUNE_LOG_PERIOD_MS / FX_RENDER_PERIOD_MS))
    {
      n = 0;
      ESP_LOGI(TAG, "tilt=%+.2f T=%.2f C=%.2f L=%.2f | peak %.2f/%.2f/%.2f | fire=%u",
               g_imu.tilt,
               g_gest_feat_thrust, g_gest_feat_cloud, g_gest_feat_lift,
               g_peak_thrust, g_peak_cloud, g_peak_lift,
               (unsigned)g_gesture_count);
    }
#endif

    vTaskDelayUntil(&last, pdMS_TO_TICKS(FX_RENDER_PERIOD_MS));
  }
}

#endif /* !TFT_DEMO_ENABLE */

/* -------------------------------------------------------------------------- */

#if (TFT_DEMO_ENABLE) || (TFT_SLIDESHOW_ENABLE)

/**
 * TFT 轮播：独立测屏和正常固件共用同一个入口。
 *
 * 独立模式（TFT_DEMO_ENABLE=1）：app_main 直接调用，不跑正常固件。
 * 集成模式（TFT_SLIDESHOW_ENABLE=1）：app_main 在 app_init 前创建为低优先级任务，
 * IMU / 灯带 / 屏幕各自运行；初始化失败只关屏幕，正常固件继续跑。
 * 图片每张 TFT_DEMO_SLIDE_MS 切换一次；两张图都居中裁成 240×240。
 */
static void tft_task(void *arg)
{
  uint8_t image = 0;

  (void)arg;

  if (bsp_tft_init() != 0u)
  {
    ESP_LOGE(TAG, "TFT init failed -- screen disabled; normal firmware continues");
    return;
  }

  ESP_LOGI(TAG, "TFT slideshow: %u image(s), %u ms per image",
           (unsigned)BSP_TFT_IMAGE_COUNT, (unsigned)TFT_DEMO_SLIDE_MS);

  for (;;)
  {
    if (bsp_tft_show_image(image) != 0u)
    {
      ESP_LOGE(TAG, "TFT image %u failed", (unsigned)image);
    }
    else
    {
      ESP_LOGI(TAG, "TFT slideshow: image %u/%u",
               (unsigned)(image + 1u), (unsigned)BSP_TFT_IMAGE_COUNT);
    }

    image++;
    if (image >= BSP_TFT_IMAGE_COUNT)
    {
      image = 0;
    }

    vTaskDelay(pdMS_TO_TICKS(TFT_DEMO_SLIDE_MS));
  }
}

#endif /* TFT_DEMO_ENABLE || TFT_SLIDESHOW_ENABLE */

/* -------------------------------------------------------------------------- */

void app_main(void)
{
#if (TFT_DEMO_ENABLE)
  ESP_LOGI(TAG, "TFT standalone demo mode (IMU / LEDs / audio skipped)");
  tft_task(NULL);
#else
#if (TFT_SLIDESHOW_ENABLE)
  if (xTaskCreatePinnedToCore(tft_task, "tft", TFT_TASK_STACK, NULL,
                              TFT_TASK_PRIO, NULL, APP_CORE) != pdPASS)
  {
    ESP_LOGE(TAG, "failed to create tft_task");
  }
#endif

  app_init();

  if (xTaskCreatePinnedToCore(imu_task, "imu", IMU_TASK_STACK, NULL,
                              IMU_TASK_PRIO, NULL, APP_CORE) != pdPASS)
  {
    ESP_LOGE(TAG, "failed to create imu_task");
  }

  if (xTaskCreatePinnedToCore(led_task, "led", LED_TASK_STACK, NULL,
                              LED_TASK_PRIO, NULL, APP_CORE) != pdPASS)
  {
    ESP_LOGE(TAG, "failed to create led_task");
  }

  ESP_LOGI(TAG, "tasks started on core %d (imu %dHz, led %dHz)",
           APP_CORE, IMU_SAMPLE_HZ, 1000 / FX_RENDER_PERIOD_MS);

  /* app_main 返回后 main 任务被删除；IMU/LED 任务（以及可选的 TFT 任务）继续跑 */
#endif /* TFT_DEMO_ENABLE */
}
