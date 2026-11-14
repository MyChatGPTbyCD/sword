/**
  ******************************************************************************
  * @file    bsp_time.h
  * @brief   时间基准。裸机走 HAL_GetTick，上 FreeRTOS 后只换这一个实现。
  ******************************************************************************
  */

#ifndef __BSP_TIME_H
#define __BSP_TIME_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* 毫秒级时间戳，32 位回绕安全（比较一律用 (now - last) >= x 的写法）*/
uint32_t bsp_time_ms(void);

/* 毫秒级忙等。只允许在上电初始化阶段用，运行期一律用节拍调度 */
void bsp_time_delay_ms(uint32_t ms);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_TIME_H */
