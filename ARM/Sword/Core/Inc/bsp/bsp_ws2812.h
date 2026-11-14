/**
  ******************************************************************************
  * @file    bsp_ws2812.h
  * @brief   WS2812B 灯带驱动（41 颗，U 形折返，TIM3_CH1 + DMA）
  *
  *          灯效**不许**直接按 LED 下标渲染 —— 灯带是 U 形的，
  *          左 22 颗（柄->尖）+ 右 19 颗（尖->柄）。
  *          一律用「剑身位置」接口：pos 0 = 剑柄，pos BLADE_POS_NUM-1 = 剑尖，
  *          写入后 commit() 自动镜像到左右两侧。
  ******************************************************************************
  */

#ifndef __BSP_WS2812_H
#define __BSP_WS2812_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 初始化：清零缓冲、预计算位置映射表。不启动 DMA */
void bsp_ws2812_init(void);

/* 把「剑身位置」刷成某个颜色（内部只改位置缓冲，不产生总线动作）*/
void bsp_ws2812_set_pos(uint8_t pos, uint8_t r, uint8_t g, uint8_t b);

/* 整条剑身刷同一个颜色 */
void bsp_ws2812_fill(uint8_t r, uint8_t g, uint8_t b);

/* 位置缓冲清零（下一次 commit 变全灭）*/
void bsp_ws2812_clear(void);

/* 直接指定物理下标写色（仅自检/排线诊断用；会被下一次 set_pos+commit 覆盖）*/
void bsp_ws2812_set_led_raw(uint16_t idx, uint8_t r, uint8_t g, uint8_t b);

/* 退出 raw 模式，回到正常的位置空间渲染 */
void bsp_ws2812_exit_raw(void);

/* 构建波形并启动 DMA。
 * 返回 1 = 已发出；0 = 上一帧还没发完（本帧丢弃，绝不阻塞等待）。
 * 一帧 41*24+50 = 1034 槽 * 1.25us ≈ 1.29ms。 */
uint8_t bsp_ws2812_commit(void);

/* 上一帧是否还在发送 */
uint8_t bsp_ws2812_is_busy(void);

/* 上电自检：逐颗点亮一遍，肉眼确认 41 颗有没有虚焊/接反（会阻塞）*/
void bsp_ws2812_selftest(void);

/* 兜底超时触发次数。正常运行应恒为 0；一直涨说明 DMA 完成回调没进来 */
extern uint16_t g_ws2812_timeout_recover;

#ifdef __cplusplus
}
#endif

#endif /* __BSP_WS2812_H */
