/**
  ******************************************************************************
  * @file    bsp_jq8900.h
  * @brief   JQ8900-16P 语音模块驱动（USART1 / PA9 TX / PA10 RX / 9600 8N1）
  *
  *          协议：AA <命令> <数据长度> <数据...> <SM>
  *          SM = 前面所有字节的累加和（含 0xAA），取低 8 位。
  *          来源：JQ8900-16P语音模块使用说明书V1.3 第 8.4 节。
  ******************************************************************************
  */

#ifndef __BSP_JQ8900_H
#define __BSP_JQ8900_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 盘符定义 */
#define JQ_DISK_UDISK     0x01u
#define JQ_DISK_FLASH     0x02u
#define JQ_DISK_SD        0x03u

/* 上电初始化：等模块起振 -> 设音量 -> 切盘符 */
void bsp_jq8900_init(void);

void bsp_jq8900_set_volume(uint8_t vol);          /* 0..30 */
void bsp_jq8900_volume_up(void);
void bsp_jq8900_volume_down(void);

void bsp_jq8900_switch_disk(uint8_t disk);

void bsp_jq8900_play(void);                        /* 播放 / 从头播当前曲 */
void bsp_jq8900_pause(void);
void bsp_jq8900_stop(void);

void bsp_jq8900_play_track(uint16_t track);        /* 指定曲目（从 1 开始）*/
void bsp_jq8900_insert_track(uint8_t disk, uint16_t track);  /* 插播，播完回到插播点 */

/* 上一次发送的 HAL 返回值，0 = OK。调试用 */
extern uint8_t bsp_jq8900_last_ret;

#ifdef __cplusplus
}
#endif

#endif /* __BSP_JQ8900_H */
