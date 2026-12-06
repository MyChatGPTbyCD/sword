/**
  ******************************************************************************
  * @file    app_event.h
  * @brief   事件队列（环形缓冲）
  *
  *          动作识别 -> 事件 -> 灯效/音效 之间用队列解耦：
  *          识别侧只管 push，执行侧只管 pop。
  *
  *          ⚠️ ESP32 版沿用无锁单生产者单消费者实现，**前提是 push 和 pop
  *          跑在同一个核上**。当前 imu_task 和 led_task 都钉在 core 1，成立。
  *          以后如果把它们拆到两个核，必须换成 xQueue 或加内存屏障，
  *          否则 volatile 挡不住 Xtensa 的乱序。
  ******************************************************************************
  */

#ifndef __APP_EVENT_H
#define __APP_EVENT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 动作 ID */
typedef enum
{
  GEST_NONE = 0,
  GEST_THRUST,      /* 刺：沿剑身向前送 */
  GEST_CLOUD,       /* 云：剑身在水平面内移动 */
  GEST_LIFT,        /* 撩：剑尖向上走 */
  GEST_CHOP         /* 劈：剑尖向下（保留，V2 再开）*/
} gest_id_t;

typedef struct
{
  uint8_t  id;      /* gest_id_t */
  int8_t   dir;     /* 方向：见 app_gesture.c 的注释 */
  uint32_t t_ms;    /* 发生时刻 */
} gest_event_t;

#define APP_EVENT_QUEUE_LEN   8

void    app_event_init(void);

/* 1 = 入队成功，0 = 队列满（丢弃，不阻塞）*/
uint8_t app_event_push(const gest_event_t *e);

/* 1 = 取到事件，0 = 队列空 */
uint8_t app_event_pop(gest_event_t *e);

/* 当前积压数量，调试用 */
uint8_t app_event_count(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_EVENT_H */
