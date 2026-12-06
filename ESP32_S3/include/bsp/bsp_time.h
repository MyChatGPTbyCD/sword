/**
  ******************************************************************************
  * @file    bsp_time.h
  * @brief   时间基准。ESP32 版走 esp_timer（微秒级，不受 FreeRTOS tick 影响）。
  *
  *          ARM 版这里换的是 HAL_GetTick；接口一模一样，所以 app 层不用动。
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

/* 微秒级时间戳（64 位）。需要比 1ms 更细的间隔测量时用 */
int64_t  bsp_time_us(void);

/* 毫秒级延时。初始化阶段和任务里都能用（内部走 vTaskDelay）*/
void bsp_time_delay_ms(uint32_t ms);

/* 微秒级忙等。只在必须紧贴硬件的场合（如 WS2812 帧尾复位）用，
 * 别在循环里拿它当 sleep。 */
void bsp_time_delay_us(uint32_t us);

#ifdef __cplusplus
}
#endif

#endif /* __BSP_TIME_H */
