/**
  ******************************************************************************
  * @file    bsp_audio.h
  * @brief   音效接口（ESP32 版暂时是空实现）
  *
  *          为什么还留着这层：上层 app_sword 里「识别到动作 -> 出声」这条
  *          链路是业务逻辑，换硬件不该动业务。所以接口定死，
  *          实现可以换：
  *
  *            现在  bsp_audio.c        只打串口日志，不发声
  *            以后  I2S + MAX98357A    16MB Flash 直接存音频，扔掉 JQ8900
  *            或者  接回 JQ8900        把 ARM 版那套 8.4 协议搬过来即可
  *
  *          三种实现，app 层一行都不用改。
  ******************************************************************************
  */

#ifndef __BSP_AUDIO_H
#define __BSP_AUDIO_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 初始化。空实现也要能调，失败不阻塞启动 */
void bsp_audio_init(void);

/* 播放指定曲目号（1 起）。track = 0 视为「不播」，直接返回。
 * 非阻塞：立刻返回，不等待播完。 */
void bsp_audio_play_track(uint8_t track);

/* 总共放了多少次，调试用 */
extern uint16_t g_audio_play_count;

#ifdef __cplusplus
}
#endif

#endif /* __BSP_AUDIO_H */
