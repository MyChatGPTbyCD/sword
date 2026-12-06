/**
  ******************************************************************************
  * @file    bsp_log.h
  * @brief   日志接口 —— 业务层只认这三个宏，不直接包含 esp_log.h
  *
  *          为什么要多这一层：
  *          app/ 下的代码是「不管跑在什么芯片上都成立」的业务逻辑。
  *          一旦里面出现 ESP_LOGI，它就绑死在 ESP-IDF 上了，
  *          以后想搬回 STM32 还得逐个替换。所以在 BSP 层收口。
  *
  *          换平台只改这个文件：
  *            ESP32  -> ESP_LOGx（现在这样）
  *            STM32  -> printf / SEGGER_RTT_printf / 空实现
  ******************************************************************************
  */

#ifndef __BSP_LOG_H
#define __BSP_LOG_H

#ifdef __cplusplus
extern "C" {
#endif

#include "esp_log.h"

#define BSP_LOGE(tag, fmt, ...)   ESP_LOGE(tag, fmt, ##__VA_ARGS__)
#define BSP_LOGW(tag, fmt, ...)   ESP_LOGW(tag, fmt, ##__VA_ARGS__)
#define BSP_LOGI(tag, fmt, ...)   ESP_LOGI(tag, fmt, ##__VA_ARGS__)
#define BSP_LOGD(tag, fmt, ...)   ESP_LOGD(tag, fmt, ##__VA_ARGS__)

#ifdef __cplusplus
}
#endif

#endif /* __BSP_LOG_H */
