/**
  ******************************************************************************
  * @file    app_sword.h
  * @brief   顶层：把「动作识别 -> 灯效 / 音效」串起来，并提供整机唯一的入口
  *
  *          main.c 只调这两个函数，业务逻辑全在这里往下分层。
  ******************************************************************************
  */

#ifndef __APP_SWORD_H
#define __APP_SWORD_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 上电初始化：灯带自检 -> 语音模块 -> 传感器标定 -> 各模块就绪 */
void app_init(void);

/* 整机节拍：主循环里反复调用，内部自己限流（传感器 200Hz / 灯效 60Hz）*/
void app_sword_tick(void);

/* ---- Keil Watch 调试用 ---- */
extern uint8_t  g_mpu_init_rc;      /* 0 正常，1 通信失败，2 配置失败 */
extern uint8_t  g_gesture_count;    /* 累计识别到的动作数 */
extern uint8_t  g_last_gesture_id;  /* 最近一次动作 ID */
extern int8_t   g_last_gesture_dir;
extern uint32_t g_sword_tick_count; /* 主循环跑了多少拍，判断有没有卡死 */

#ifdef __cplusplus
}
#endif

#endif /* __APP_SWORD_H */
