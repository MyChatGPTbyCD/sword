/**
  ******************************************************************************
  * @file    bsp_jq8900.c
  * @brief   JQ8900-16P 语音模块驱动实现
  *
  *  注意：USART1 (9600) 从此**专供语音模块**，不要再拿它 printf 调试，
  *        否则调试字符会被当成指令帧喂给模块（模块会忽略非法帧，但偶发误动作）。
  *        调试一律走 Keil Watch（SWD-0007）。
  ******************************************************************************
  */

#include "bsp_jq8900.h"
#include "bsp_config.h"
#include "bsp_time.h"
#include "usart.h"

#define JQ_HDR          0xAAu
#define JQ_TX_TIMEOUT   500u

/* 命令字（说明书 8.4）*/
#define JQ_CMD_PLAY         0x02u
#define JQ_CMD_PAUSE        0x03u
#define JQ_CMD_STOP         0x04u
#define JQ_CMD_PLAY_TRACK   0x07u
#define JQ_CMD_DISK         0x0Bu
#define JQ_CMD_VOL_SET      0x13u
#define JQ_CMD_VOL_UP       0x14u
#define JQ_CMD_VOL_DOWN     0x15u
#define JQ_CMD_INSERT_TRACK 0x16u

uint8_t bsp_jq8900_last_ret = 0;

/* -------------------------------------------------------------------------- */

/* 组帧并发送：AA cmd len data[0..len-1] SM */
static void jq_send(uint8_t cmd, const uint8_t *data, uint8_t len)
{
  uint8_t frame[8];
  uint8_t sum = 0;
  uint8_t n = 0;
  uint8_t i;

  frame[n++] = JQ_HDR;
  frame[n++] = cmd;
  frame[n++] = len;

  for (i = 0; i < len; i++)
  {
    frame[n++] = data[i];
  }

  for (i = 0; i < n; i++)
  {
    sum = (uint8_t)(sum + frame[i]);
  }
  frame[n++] = sum;

  /* 一次性整帧发出：分两次 Transmit 中间会插进 1 个字节的间隔，
   * 9600 下模块校验窗口虽然够，但没必要冒险。 */
  bsp_jq8900_last_ret = HAL_UART_Transmit(&huart1, frame, n, JQ_TX_TIMEOUT);
}

/* 只有命令字、无数据的指令 */
static void jq_send_simple(uint8_t cmd)
{
  jq_send(cmd, (const uint8_t *)0, 0);
}

/* -------------------------------------------------------------------------- */

void bsp_jq8900_init(void)
{
  /* 模块上电要时间起振，太早发指令会吞帧 */
  bsp_time_delay_ms(JQ8900_BOOT_DELAY_MS);

  bsp_jq8900_set_volume(JQ8900_VOLUME);
  bsp_time_delay_ms(30);

  bsp_jq8900_switch_disk(JQ8900_DISK_FLASH);
  bsp_time_delay_ms(50);
}

void bsp_jq8900_set_volume(uint8_t vol)
{
  uint8_t d[1];
  if (vol > 30u)
  {
    vol = 30u;
  }
  d[0] = vol;
  jq_send(JQ_CMD_VOL_SET, d, 1);
}

void bsp_jq8900_volume_up(void)
{
  jq_send_simple(JQ_CMD_VOL_UP);
}

void bsp_jq8900_volume_down(void)
{
  jq_send_simple(JQ_CMD_VOL_DOWN);
}

void bsp_jq8900_switch_disk(uint8_t disk)
{
  uint8_t d[1];
  d[0] = disk;
  jq_send(JQ_CMD_DISK, d, 1);
}

void bsp_jq8900_play(void)
{
  jq_send_simple(JQ_CMD_PLAY);
}

void bsp_jq8900_pause(void)
{
  jq_send_simple(JQ_CMD_PAUSE);
}

void bsp_jq8900_stop(void)
{
  jq_send_simple(JQ_CMD_STOP);
}

void bsp_jq8900_play_track(uint16_t track)
{
  uint8_t d[2];
  if (track == 0u)
  {
    return;
  }
  d[0] = (uint8_t)(track >> 8);
  d[1] = (uint8_t)(track & 0xFFu);
  jq_send(JQ_CMD_PLAY_TRACK, d, 2);
}

void bsp_jq8900_insert_track(uint8_t disk, uint16_t track)
{
  uint8_t d[3];
  if (track == 0u)
  {
    return;
  }
  d[0] = disk;
  d[1] = (uint8_t)(track >> 8);
  d[2] = (uint8_t)(track & 0xFFu);
  jq_send(JQ_CMD_INSERT_TRACK, d, 3);
}
