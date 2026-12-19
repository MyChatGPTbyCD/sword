/**
  ******************************************************************************
  * @file    bsp_tft.h
  * @brief   1.28 寸圆形 TFT（GC9A01，240×240，SPI）台架测试接口
  *
  * 实物是「方形蓝色 PCB + 圆形屏幕」的 8 针模组：
  *   GND VCC SCL SDA RES DC CS BLK
  * 屏的 SCL/SDA 是 SPI 的时钟/数据（SDA 即 MOSI），不是 I2C。
  *
  * 图片以 240×240 RGB565、高字节在前的二进制形式编进固件，
  * 由 bsp_tft_show_image() 整帧写入屏幕显存。
  ******************************************************************************
  */

#ifndef __BSP_TFT_H
#define __BSP_TFT_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_TFT_WIDTH       240
#define BSP_TFT_HEIGHT      240
#define BSP_TFT_IMAGE_COUNT 2

/* 初始化 SPI + GC9A01，清黑屏并打开背光。
 * 返回 0 = 成功，1 = 失败（具体原因看串口日志）。 */
uint8_t bsp_tft_init(void);

/* 背光开关。1 = 亮，0 = 灭。 */
void bsp_tft_backlight(uint8_t on);

/* 整屏填一种 RGB565 颜色（高字节在前）。 */
uint8_t bsp_tft_fill(uint16_t rgb565);

/* 显示第 index 张内嵌图片（0 或 1）。返回 0 = 成功。 */
uint8_t bsp_tft_show_image(uint8_t index);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_TFT_H */
