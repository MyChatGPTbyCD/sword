/**
  ******************************************************************************
  * @file    bsp_time.c
  * @brief   时间基准实现（ESP32 版）
  *
  *          为什么不直接用 xTaskGetTickCount()：
  *          FreeRTOS tick 是 1ms（CONFIG_FREERTOS_HZ=1000），够用但不够细；
  *          esp_timer 是微秒级的，且不受调度影响，200Hz 采样用它更稳。
  *          两个都给出来，上层按需要选。
  ******************************************************************************
  */

#include "bsp_time.h"

#include "esp_rom_sys.h"
#include "esp_timer.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

uint32_t bsp_time_ms(void)
{
  /* esp_timer_get_time() 返回 int64_t 微秒。除以 1000 再截成 32 位，
   * 约 49.7 天回绕一次，所有比较都写成 (now - last) 所以回绕安全。 */
  return (uint32_t)(esp_timer_get_time() / 1000LL);
}

int64_t bsp_time_us(void)
{
  return esp_timer_get_time();
}

void bsp_time_delay_ms(uint32_t ms)
{
  TickType_t ticks;

  if (ms == 0u)
  {
    return;
  }

  ticks = pdMS_TO_TICKS(ms);
  if (ticks == 0u)
  {
    ticks = 1u;              /* 不足 1 tick 也让它让出一次 CPU */
  }
  vTaskDelay(ticks);
}

void bsp_time_delay_us(uint32_t us)
{
  /* 忙等。只在 WS2812 帧尾复位这种「必须精确、且只有几十微秒」的场合用 */
  esp_rom_delay_us(us);
}
