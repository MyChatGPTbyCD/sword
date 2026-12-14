/**
  ******************************************************************************
  * @file    bsp_ws2812.h
  * @brief   WS2812B 灯带驱动（ESP32-S3 / RMT）
  *
  *          灯效**不许**直接按 LED 下标渲染 —— 一律用「剑身位置」接口：
  *          pos 0 = 剑柄，pos BLADE_POS_NUM-1 = 剑尖，
  *          写入后 commit() 自动映射到真实灯珠（U 形会镜像到左右两侧）。
  *
  *          和 ARM 版的行为差异：
  *          ARM 版是 DMA 异步发送、发不完就丢帧（commit 返回 0）；
  *          ESP32 版 RMT 发送是**同步等完成**的（一帧 1.3ms）。
  *          因为调用方是独立的 led 任务，等 1.3ms 不影响别的活，
  *          换来的是绝不会丢帧、绝不会出现撕裂。
  ******************************************************************************
  */

#ifndef __BSP_WS2812_H
#define __BSP_WS2812_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 初始化：建 RMT 通道 + 编码器，预计算位置映射表 */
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

/* 构建波形并发送。
 * 返回 1 = 已发出；0 = 发送失败（RMT 超时/通道没建好），这一帧丢掉。
 * 一帧 41*24 位 ≈ 1.03ms + 90us 复位。 */
uint8_t bsp_ws2812_commit(void);

/* 上一帧是否还在发送（ESP32 版同步发送，恒返回 0，接口留着兼容）*/
uint8_t bsp_ws2812_is_busy(void);

/* 上电自检：逐颗点亮一遍，肉眼确认有没有虚焊/接反（会阻塞）*/
void bsp_ws2812_selftest(void);

/* 台架探灯：只点亮 **首(红) / 中(绿) / 尾(蓝)** 三颗，其余全灭，同步发送一帧。
 * 用来测灯带通不通、颗数对不对、数据方向对不对（见 bsp_config.h 的 WS2812_PROBE3_*）。*/
void bsp_ws2812_probe_three(void);

/* 台架流水灯：step 每次 +1 光点前进一格（带尾迹），每圈换一个颜色（红→绿→蓝）。
 * 返回 1 = 这一帧发出去了。只在 WS2812_PROBE_FLOW_ENABLE=1 的测试固件里用。 */
uint8_t bsp_ws2812_probe_flow_step(uint32_t step);

/* 发送超时/失败次数。正常运行应恒为 0 */
extern uint16_t g_ws2812_timeout_recover;

#ifdef __cplusplus
}
#endif

#endif /* __BSP_WS2812_H */
