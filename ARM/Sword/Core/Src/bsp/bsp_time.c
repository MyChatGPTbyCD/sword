/**
  ******************************************************************************
  * @file    bsp_time.c
  * @brief   时间基准实现（裸机版）
  *
  *          上 FreeRTOS 后：把 bsp_time_ms() 换成 xTaskGetTickCount()，
  *          bsp_time_delay_ms() 换成 vTaskDelay(pdMS_TO_TICKS(ms))，其它文件不用动。
  ******************************************************************************
  */

#include "bsp_time.h"
#include "main.h"

uint32_t bsp_time_ms(void)
{
  return HAL_GetTick();
}

void bsp_time_delay_ms(uint32_t ms)
{
  HAL_Delay(ms);
}
