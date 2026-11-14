/**
  ******************************************************************************
  * @file    app_sword.c
  * @brief   顶层编排：初始化序列 + 主循环节拍 + 事件到光效/音效的映射
  *
  *  RTOS-ready 约定（这块以后拆任务时是现成的）：
  *    - 本文件所有函数都不阻塞（除了 app_init 里的上电标定）
  *    - 传感器 = 200Hz 节拍任务；灯效 = 60Hz 节拍任务；音效 = 事件任务
  *    - 中断/回调只置标志位，不做运算（SWD-0014）
  ******************************************************************************
  */

#include "app_sword.h"
#include "app_event.h"
#include "app_gesture.h"
#include "app_imu.h"
#include "app_light.h"

#include "bsp_config.h"
#include "bsp_jq8900.h"
#include "bsp_mpu6050.h"
#include "bsp_time.h"
#include "bsp_ws2812.h"

uint8_t  g_mpu_init_rc     = 0;
uint8_t  g_gesture_count   = 0;
uint8_t  g_last_gesture_id = GEST_NONE;
int8_t   g_last_gesture_dir = 0;
uint32_t g_sword_tick_count = 0;

static uint32_t s_last_imu;

/* -------------------------------------------------------------------------- */

/* 传感器初始化失败时亮红灯，肉眼立刻能看出是传感器挂了还是灯带挂了 */
static void indicate_fault(void)
{
  uint8_t p;
  for (p = 0; p < BLADE_POS_NUM; p++)
  {
    bsp_ws2812_set_pos(p, 255, 0, 0);
  }
  (void)bsp_ws2812_commit();
}

/* 一个动作触发了：出光效 + 出音效 */
static void on_gesture(const gest_event_t *ev, uint32_t now_ms)
{
  switch (ev->id)
  {
    case GEST_THRUST:
      app_light_play(FX_THRUST, 0, now_ms);
      bsp_jq8900_play_track(SFX_TRACK_THRUST);
      break;

    case GEST_CLOUD:
      app_light_play(FX_CLOUD, ev->dir, now_ms);
      bsp_jq8900_play_track(SFX_TRACK_CLOUD);
      break;

    case GEST_LIFT:
      app_light_play(FX_LIFT, 0, now_ms);
      bsp_jq8900_play_track(SFX_TRACK_LIFT);
      break;

    default:
      break;
  }

  g_last_gesture_id  = ev->id;
  g_last_gesture_dir = ev->dir;
  g_gesture_count++;
}

/* -------------------------------------------------------------------------- */

void app_init(void)
{
  uint32_t now;

  /* 1) 灯带先起来，并且逐颗自检一遍：41 颗哪颗不亮一眼就看出来 */
  bsp_ws2812_init();
  bsp_ws2812_selftest();

  /* 2) 语音模块：等起振 -> 设音量 -> 切 SPI FLASH 盘 */
  bsp_jq8900_init();

  /* 3) 传感器：探活 + 配量程 + 静止标定陀螺零偏（这 1 秒别动板子）*/
  g_mpu_init_rc = bsp_mpu6050_init();
  if (g_mpu_init_rc == 0u)
  {
    bsp_mpu6050_calibrate(IMU_CALIB_MS);
  }
  else
  {
    indicate_fault();
  }

  /* 4) 算法层就绪 */
  app_imu_init();
  app_event_init();

  now = bsp_time_ms();
  app_gesture_init(now);        /* 内部会把 0.8s 防误触静默期算进去 */
  app_light_init();
  app_light_tick(now);          /* 先出一帧待机呼吸，别让剑黑着 */

  s_last_imu = now - IMU_PERIOD_MS;   /* 保证第一拍立刻采样 */

#if (SFX_TRACK_BOOT != 0)
  if (g_mpu_init_rc == 0u)
  {
    bsp_jq8900_play_track(SFX_TRACK_BOOT);
  }
#endif
}

/* -------------------------------------------------------------------------- */

void app_sword_tick(void)
{
  uint32_t     now;
  gest_event_t ev;

  now = bsp_time_ms();
  g_sword_tick_count++;

  /* 传感器节拍：200Hz。I2C 一次突发读 14 字节，400kHz 下约 0.38ms */
  if ((uint32_t)(now - s_last_imu) >= IMU_PERIOD_MS)
  {
    s_last_imu = now;
    app_imu_update();
    app_gesture_update(now);
  }

  /* 事件消费：识别与执行解耦，以后换成 RTOS 队列时这里不用改 */
  while (app_event_pop(&ev) != 0u)
  {
    on_gesture(&ev, now);
  }

  /* 灯效渲染：内部限流 60Hz，不够一顿就自己返回 */
  app_light_tick(now);
}
