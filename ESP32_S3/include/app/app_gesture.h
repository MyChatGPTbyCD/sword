/**
  ******************************************************************************
  * @file    app_gesture.h
  * @brief   动作识别（刺 / 云 / 撩）
  *
  *          用 app_imu 算出来的三份正交特征做判定，全部带「余量」标定量，
  *          不要求动作标准 —— 详见 bsp_config.h 第四节。
  *
  *          判定结果通过 app_event 队列交给上层，本模块不碰灯、不碰音效。
  ******************************************************************************
  */

#ifndef __APP_GESTURE_H
#define __APP_GESTURE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* now_ms 传进来而不是模块内部取，方便以后换成 RTOS 的 tick */
void app_gesture_init(uint32_t now_ms);
void app_gesture_update(uint32_t now_ms);

/* ---------------- Keil Watch 调试用（全局，改完阈值挥两下就看出来）---------------- */
extern float   g_gest_feat_thrust;   /* 归一化强度，>=1.0 表示达到门限 */
extern float   g_gest_feat_cloud;
extern float   g_gest_feat_lift;

extern uint8_t g_gest_hit_thrust;    /* 1 = 本拍这一招的条件全部满足 */
extern uint8_t g_gest_hit_cloud;
extern uint8_t g_gest_hit_lift;

extern uint8_t g_gest_last_id;       /* 最近一次真正触发的事件 ID */
extern int8_t  g_gest_last_dir;
extern uint32_t g_gest_fire_count;   /* 累计触发次数，判断是否还在工作 */
extern uint8_t g_gest_armed;         /* 1 = 已过防误触静默期 */

#ifdef __cplusplus
}
#endif

#endif /* __APP_GESTURE_H */
