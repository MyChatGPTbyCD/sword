/**
  ******************************************************************************
  * @file    app_event.c
  * @brief   事件队列实现（单生产者单消费者环形缓冲，裸机无锁）
  ******************************************************************************
  */

#include "app_event.h"

static gest_event_t s_buf[APP_EVENT_QUEUE_LEN];
static volatile uint8_t s_head;   /* 写入位置 */
static volatile uint8_t s_tail;   /* 读出位置 */

void app_event_init(void)
{
  s_head = 0;
  s_tail = 0;
}

uint8_t app_event_push(const gest_event_t *e)
{
  uint8_t next;

  if (e == 0)
  {
    return 0;
  }

  next = (uint8_t)((s_head + 1u) % APP_EVENT_QUEUE_LEN);
  if (next == s_tail)
  {
    return 0;                     /* 满了就丢，绝不阻塞 */
  }

  s_buf[s_head] = *e;
  s_head = next;
  return 1;
}

uint8_t app_event_pop(gest_event_t *e)
{
  if ((e == 0) || (s_head == s_tail))
  {
    return 0;
  }

  *e = s_buf[s_tail];
  s_tail = (uint8_t)((s_tail + 1u) % APP_EVENT_QUEUE_LEN);
  return 1;
}

uint8_t app_event_count(void)
{
  uint8_t h = s_head;
  uint8_t t = s_tail;
  return (uint8_t)((h >= t) ? (h - t) : (APP_EVENT_QUEUE_LEN - t + h));
}
