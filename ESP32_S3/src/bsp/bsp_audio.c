/**
  ******************************************************************************
  * @file    bsp_audio.c
  * @brief   音效实现 —— 当前是「空实现 + 日志」
  *
  *          这一版没有音频硬件：JQ8900 先不接，16MB Flash 直接存音频的方案
  *          也还没上。但上层「动作 -> 出声」的业务链路保持不变，
  *          所以这里只打印是第几号曲目，用串口日志代替耳朵。
  *
  *          以后换真实现时，只改这个文件：
  *            I2S + MAX98357A   -> 读 Flash 里的音频，i2s_channel_write()
  *            接回 JQ8900       -> 把 ARM 版的 8.4 协议搬过来，发 UART 帧
  *          bsp_audio.h 的接口一个字都不用动。
  ******************************************************************************
  */

#include "bsp_audio.h"
#include "bsp_config.h"

#include "esp_log.h"

static const char *TAG = "audio";

uint16_t g_audio_play_count = 0;

void bsp_audio_init(void)
{
  ESP_LOGI(TAG, "no audio hardware yet (JQ8900 removed), log-only mode");
}

void bsp_audio_play_track(uint8_t track)
{
  if (track == 0u)
  {
    return;                 /* 0 = 不播 */
  }

  g_audio_play_count++;

#if SFX_LOG_ENABLE
  ESP_LOGI(TAG, "play track %u", (unsigned)track);
#else
  (void)track;
#endif
}
