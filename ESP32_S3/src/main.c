/**
 * @file    main.c
 * @brief   青莲剑宗·光剑 —— ESP32-S3 入口
 *
 * 这一层是**平台层**，负责三件只有 ESP32 才关心的事：
 *   1. 起 FreeRTOS 任务（周期、优先级、绑哪个核）
 *   2. 把 esp_timer 的时间喂给 app 层的步进函数
 *   3. 周期性把调试量打到串口（替代 ARM 版的 Keil Watch）
 *
 * 业务逻辑一行都不在这里 —— 全在 app/ 下。
 * 想改采样率/帧率/任务优先级，只改这个文件的宏。
 *
 * ---- 为什么两个任务都钉在 core 1 ----
 * ESP32-S3 是双核，core 0（PRO_CPU）默认被 WiFi/BT 协议栈和系统任务占用。
 * 把 200Hz 的 IMU 采样和 60fps 的灯效都放到 core 1（APP_CPU），
 * 以后开了 WiFi 也不会因为射频中断把采样节拍打乱。
 *
 * ---- 两个任务必须同核的原因 ----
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
#include "bsp_time.h"

static const char *TAG = "main";

/* ---------------- 任务参数（要调就改这里）---------------- */
#define APP_CORE              1       /* 0 = PRO_CPU, 1 = APP_CPU */
#define IMU_TASK_STACK        4096
#define IMU_TASK_PRIO         10      /* 比灯效高：采样节拍不能丢 */
#define LED_TASK_STACK        4096
#define LED_TASK_PRIO         5

/* -------------------------------------------------------------------------- */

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

/* -------------------------------------------------------------------------- */

void app_main(void)
{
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

  /* app_main 返回后 main 任务被删除，上面两个任务继续跑 */
}
