/**
  ******************************************************************************
  * @file    app_sword.h
  * @brief   顶层：把「动作识别 -> 灯效 / 音效」串起来
  *
  *          ESP32 版和 ARM 版的结构差异：
  *
  *          ARM 版：main 里一个 while(1) 反复调 app_sword_tick()，
  *                  内部按时间戳自己限流（传感器 200Hz / 灯效 60Hz）。
  *
  *          ESP32 版：拆成两个**被任务调用**的步进函数，由 main.c 的
  *                  FreeRTOS 任务按固定周期驱动。本文件不含任何 RTOS 调用，
  *                  也不含任何 gpio/esp_* 符号（SWD-0013），纯业务编排。
  *
  *          这样拆的好处：以后想改任务优先级/核绑定/换成 esp_timer 驱动，
  *          只动 main.c，业务逻辑一行不用碰。
  ******************************************************************************
  */

#ifndef __APP_SWORD_H
#define __APP_SWORD_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 上电初始化：灯带自检 -> 音频 -> 传感器标定 -> 各模块就绪
 * 注意：内部会阻塞约 1 秒（陀螺零偏标定），这期间板子必须静止。 */
void app_init(void);

/* 传感器步进：读一次 IMU + 算特征 + 判动作，然后 push 事件。
 * 调用频率必须是 IMU_SAMPLE_HZ（200Hz）。 */
void app_sword_imu_step(uint32_t now_ms);

/* 灯效步进：消费事件队列（动作 -> 光效/音效）+ 渲染一帧。
 * 调用频率 FX_RENDER_PERIOD_MS（16ms，约 60fps）。 */
void app_sword_light_step(uint32_t now_ms);

/* 把峰值统计清零。调阈值的时候先清零，然后只做一个动作，
 * 看日志里的 max 值落在哪，比凭感觉改常数靠谱。 */
void app_sword_clear_peaks(void);

/* ---------------- 调试用全局（串口日志 / 调试器都直接看）---------------- */
extern uint8_t  g_mpu_init_rc;      /* 0 正常，1 I2C 总线，2 探活失败，3 配置失败 */
extern uint8_t  g_gesture_count;    /* 累计识别到的动作数 */
extern uint8_t  g_last_gesture_id;  /* 最近一次动作 ID */
extern int8_t   g_last_gesture_dir;
extern uint32_t g_sword_tick_count; /* 传感器步进跑了多少拍，判断有没有卡死 */

/* 上电以来见过的最大归一化强度。>=1.0 才可能触发，所以：
 *   做动作时 max 只有 0.6  -> 阈值定高了，往下调
 *   静止时 max 就接近 1.0  -> 阈值定低了，往上调 */
extern float g_peak_thrust;
extern float g_peak_cloud;
extern float g_peak_lift;

#ifdef __cplusplus
}
#endif

#endif /* __APP_SWORD_H */
