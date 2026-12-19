/**
  ******************************************************************************
  * @file    bsp_tft.c
  * @brief   1.28 寸圆形 TFT（GC9A01，240×240，SPI）台架测试驱动
  *
  * 实物：方形蓝色 PCB + 圆形 240×240 TFT，8 针
  *   GND VCC SCL SDA RES DC CS BLK
  *
  * 实现说明：
  *   - 只用 ESP-IDF 的 esp_lcd SPI panel IO，不依赖外部组件；
  *   - GC9A01 初始化序列取自 Espressif esp-bsp 的
  *     components/lcd/esp_lcd_gc9a01（Apache-2.0），并按其测试工程的
  *     BGR / X 镜像 / 颜色反相设置；
  *   - 显存窗口一次写 240×240 全屏，使用内部 DMA 缓冲区。图片本身在
  *     Flash 里，先 memcpy 到 DMA 缓冲区再发给屏幕。
  *
  * 图片格式：240×240 RGB565，高字节在前，每张 115200 字节。
  ******************************************************************************
  */

#include "bsp_tft.h"
#include "bsp_config.h"
#include "bsp_log.h"
#include "bsp_time.h"

#include <stddef.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "tft";

#define TFT_CMD_SLPOUT    0x11u
#define TFT_CMD_INVOFF    0x20u
#define TFT_CMD_INVON     0x21u
#define TFT_CMD_DISPON    0x29u
#define TFT_CMD_CASET     0x2Au
#define TFT_CMD_RASET     0x2Bu
#define TFT_CMD_RAMWR     0x2Cu
#define TFT_CMD_MADCTL    0x36u
#define TFT_CMD_COLMOD    0x3Au

#define TFT_FRAME_BYTES   ((size_t)BSP_TFT_WIDTH * BSP_TFT_HEIGHT * 2u)
#define TFT_BLIT_TIMEOUT_MS 1000u

/* 图片数据在 tft_images.c，编译成 Flash 里的只读数组。 */
extern const uint8_t tft_img_01_rgb565[240u * 240u * 2u];
extern const uint8_t tft_img_02_rgb565[240u * 240u * 2u];

static esp_lcd_panel_io_handle_t s_io = NULL;
static uint8_t *s_frame = NULL;
static SemaphoreHandle_t s_color_done = NULL;
static uint8_t s_inited = 0;

typedef struct
{
  uint8_t cmd;
  const uint8_t *data;
  uint8_t len;
} tft_init_cmd_t;

/* GC9A01 厂商初始化序列（取自 esp_lcd_gc9a01 v2.0.4 的默认表）。 */
static const tft_init_cmd_t s_init_cmds[] = {
    {0xFE, NULL, 0},
    {0xEF, NULL, 0},
    {0xEB, (const uint8_t[]){0x14}, 1},
    {0x84, (const uint8_t[]){0x60}, 1},
    {0x85, (const uint8_t[]){0xFF}, 1},
    {0x86, (const uint8_t[]){0xFF}, 1},
    {0x87, (const uint8_t[]){0xFF}, 1},
    {0x8E, (const uint8_t[]){0xFF}, 1},
    {0x8F, (const uint8_t[]){0xFF}, 1},
    {0x88, (const uint8_t[]){0x0A}, 1},
    {0x89, (const uint8_t[]){0x23}, 1},
    {0x8A, (const uint8_t[]){0x00}, 1},
    {0x8B, (const uint8_t[]){0x80}, 1},
    {0x8C, (const uint8_t[]){0x01}, 1},
    {0x8D, (const uint8_t[]){0x03}, 1},
    {0x90, (const uint8_t[]){0x08, 0x08, 0x08, 0x08}, 4},
    {0xFF, (const uint8_t[]){0x60, 0x01, 0x04}, 3},
    {0xC3, (const uint8_t[]){0x13}, 1},
    {0xC4, (const uint8_t[]){0x13}, 1},
    {0xC9, (const uint8_t[]){0x30}, 1},
    {0xBE, (const uint8_t[]){0x11}, 1},
    {0xE1, (const uint8_t[]){0x10, 0x0E}, 2},
    {0xDF, (const uint8_t[]){0x21, 0x0C, 0x02}, 3},
    {0xF0, (const uint8_t[]){0x45, 0x09, 0x08, 0x08, 0x26, 0x2A}, 6},
    {0xF1, (const uint8_t[]){0x43, 0x70, 0x72, 0x36, 0x37, 0x6F}, 6},
    {0xF2, (const uint8_t[]){0x45, 0x09, 0x08, 0x08, 0x26, 0x2A}, 6},
    {0xF3, (const uint8_t[]){0x43, 0x70, 0x72, 0x36, 0x37, 0x6F}, 6},
    {0xED, (const uint8_t[]){0x1B, 0x0B}, 2},
    {0xAE, (const uint8_t[]){0x77}, 1},
    {0xCD, (const uint8_t[]){0x63}, 1},
    {0x70, (const uint8_t[]){0x07, 0x07, 0x04, 0x0E, 0x0F, 0x09, 0x07, 0x08, 0x03}, 9},
    {0xE8, (const uint8_t[]){0x34}, 1},
    {0x60, (const uint8_t[]){0x38, 0x0B, 0x6D, 0x6D, 0x39, 0xF0, 0x6D, 0x6D}, 8},
    {0x61, (const uint8_t[]){0x38, 0xF4, 0x6D, 0x6D, 0x38, 0xF7, 0x6D, 0x6D}, 8},
    {0x62, (const uint8_t[]){0x38, 0x0D, 0x71, 0xED, 0x70, 0x70,
                             0x38, 0x0F, 0x71, 0xEF, 0x70, 0x70}, 12},
    {0x63, (const uint8_t[]){0x38, 0x11, 0x71, 0xF1, 0x70, 0x70,
                             0x38, 0x13, 0x71, 0xF3, 0x70, 0x70}, 12},
    {0x64, (const uint8_t[]){0x28, 0x29, 0xF1, 0x01, 0xF1, 0x00, 0x07}, 7},
    {0x66, (const uint8_t[]){0x3C, 0x00, 0xCD, 0x67, 0x45, 0x45, 0x10, 0x00, 0x00, 0x00}, 10},
    {0x67, (const uint8_t[]){0x00, 0x3C, 0x00, 0x00, 0x00, 0x01, 0x54, 0x10, 0x32, 0x98}, 10},
    {0x74, (const uint8_t[]){0x10, 0x45, 0x80, 0x00, 0x00, 0x4E, 0x00}, 7},
    {0x98, (const uint8_t[]){0x3E, 0x07}, 2},
    {0x99, (const uint8_t[]){0x3E, 0x07}, 2},
};

IRAM_ATTR static bool color_done_cb(esp_lcd_panel_io_handle_t io,
                                     esp_lcd_panel_io_event_data_t *edata,
                                     void *user_ctx)
{
  BaseType_t need_yield = pdFALSE;

  (void)io;
  (void)edata;
  (void)user_ctx;

  if (s_color_done != NULL)
  {
    (void)xSemaphoreGiveFromISR(s_color_done, &need_yield);
  }

  return (need_yield == pdTRUE);
}

static uint8_t tft_send_cmd(uint8_t cmd, const uint8_t *data, uint8_t len)
{
  esp_err_t err = esp_lcd_panel_io_tx_param(s_io, cmd, data, (size_t)len);

  if (err != ESP_OK)
  {
    BSP_LOGE(TAG, "cmd 0x%02X failed: %s", cmd, esp_err_to_name(err));
    return 1u;
  }

  return 0u;
}

static uint8_t tft_set_window(uint16_t x0, uint16_t y0,
                              uint16_t x1, uint16_t y1)
{
  uint8_t caset[4];
  uint8_t raset[4];

  caset[0] = (uint8_t)(x0 >> 8);
  caset[1] = (uint8_t)(x0 & 0xFFu);
  caset[2] = (uint8_t)((x1 - 1u) >> 8);
  caset[3] = (uint8_t)((x1 - 1u) & 0xFFu);

  raset[0] = (uint8_t)(y0 >> 8);
  raset[1] = (uint8_t)(y0 & 0xFFu);
  raset[2] = (uint8_t)((y1 - 1u) >> 8);
  raset[3] = (uint8_t)((y1 - 1u) & 0xFFu);

  if (tft_send_cmd(TFT_CMD_CASET, caset, 4u) != 0u)
  {
    return 1u;
  }

  return tft_send_cmd(TFT_CMD_RASET, raset, 4u);
}

static uint8_t tft_blit_frame(void)
{
  esp_err_t err;

  /* 清掉上一次异常超时可能遗留的完成信号，避免这次误判为完成。 */
  (void)xSemaphoreTake(s_color_done, 0);

  err = esp_lcd_panel_io_tx_color(s_io, TFT_CMD_RAMWR, s_frame, TFT_FRAME_BYTES);
  if (err != ESP_OK)
  {
    BSP_LOGE(TAG, "RAMWR failed: %s", esp_err_to_name(err));
    return 1u;
  }

  if (xSemaphoreTake(s_color_done, pdMS_TO_TICKS(TFT_BLIT_TIMEOUT_MS)) != pdTRUE)
  {
    BSP_LOGE(TAG, "pixel transfer timeout (%u ms)", (unsigned)TFT_BLIT_TIMEOUT_MS);
    return 1u;
  }

  return 0u;
}

static uint8_t tft_configure_pins(void)
{
  esp_err_t err;
  gpio_config_t io_conf = {0};

  io_conf.intr_type = GPIO_INTR_DISABLE;
  io_conf.mode = GPIO_MODE_OUTPUT;
  io_conf.pin_bit_mask = (1ULL << TFT_PIN_RST) | (1ULL << TFT_PIN_BLK);
  io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
  io_conf.pull_up_en = GPIO_PULLUP_DISABLE;

  err = gpio_config(&io_conf);
  if (err != ESP_OK)
  {
    BSP_LOGE(TAG, "GPIO config failed: %s", esp_err_to_name(err));
    return 1u;
  }

  /* 先关背光，初始化期间别把花屏露出来。 */
  (void)gpio_set_level(TFT_PIN_BLK, 0);
  (void)gpio_set_level(TFT_PIN_RST, 1);

  return 0u;
}

static uint8_t tft_hardware_reset(void)
{
  (void)gpio_set_level(TFT_PIN_RST, 0);
  bsp_time_delay_ms(10);
  (void)gpio_set_level(TFT_PIN_RST, 1);
  bsp_time_delay_ms(120);

  return 0u;
}

static uint8_t tft_panel_init(void)
{
  size_t i;
  uint8_t madctl = (uint8_t)TFT_MADCTL;
  uint8_t colmod = 0x55u;   /* RGB565, 16 bit/pixel */

  if (tft_send_cmd(TFT_CMD_SLPOUT, NULL, 0) != 0u)
  {
    return 1u;
  }
  bsp_time_delay_ms(100);

  if (tft_send_cmd(TFT_CMD_MADCTL, &madctl, 1) != 0u)
  {
    return 1u;
  }

  if (tft_send_cmd(TFT_CMD_COLMOD, &colmod, 1) != 0u)
  {
    return 1u;
  }

  for (i = 0; i < (sizeof(s_init_cmds) / sizeof(s_init_cmds[0])); i++)
  {
    if (tft_send_cmd(s_init_cmds[i].cmd, s_init_cmds[i].data,
                     s_init_cmds[i].len) != 0u)
    {
      return 1u;
    }
  }

  if (TFT_INVERT_COLORS != 0)
  {
    if (tft_send_cmd(TFT_CMD_INVON, NULL, 0) != 0u)
    {
      return 1u;
    }
  }
  else
  {
    if (tft_send_cmd(TFT_CMD_INVOFF, NULL, 0) != 0u)
    {
      return 1u;
    }
  }

  if (tft_send_cmd(TFT_CMD_DISPON, NULL, 0) != 0u)
  {
    return 1u;
  }
  bsp_time_delay_ms(20);

  return 0u;
}

uint8_t bsp_tft_init(void)
{
  esp_err_t err;
  spi_bus_config_t buscfg = {0};
  esp_lcd_panel_io_spi_config_t io_config = {0};

  if (s_inited != 0u)
  {
    return 0u;
  }

  if (tft_configure_pins() != 0u)
  {
    return 1u;
  }

  s_color_done = xSemaphoreCreateBinary();
  if (s_color_done == NULL)
  {
    BSP_LOGE(TAG, "failed to create color-done semaphore");
    return 1u;
  }

  buscfg.mosi_io_num = TFT_PIN_MOSI;
  buscfg.miso_io_num = -1;
  buscfg.sclk_io_num = TFT_PIN_SCLK;
  buscfg.quadwp_io_num = -1;
  buscfg.quadhd_io_num = -1;
  buscfg.max_transfer_sz = (int)TFT_FRAME_BYTES;

  err = spi_bus_initialize(TFT_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO);
  if (err != ESP_OK)
  {
    BSP_LOGE(TAG, "SPI bus init failed: %s", esp_err_to_name(err));
    return 1u;
  }

  io_config.cs_gpio_num = TFT_PIN_CS;
  io_config.dc_gpio_num = TFT_PIN_DC;
  io_config.spi_mode = 0;
  io_config.pclk_hz = TFT_SPI_HZ;
  io_config.trans_queue_depth = 1;
  io_config.on_color_trans_done = color_done_cb;
  io_config.user_ctx = NULL;
  io_config.lcd_cmd_bits = 8;
  io_config.lcd_param_bits = 8;

  err = esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)TFT_SPI_HOST,
                                 &io_config, &s_io);
  if (err != ESP_OK)
  {
    BSP_LOGE(TAG, "panel IO init failed: %s", esp_err_to_name(err));
    return 1u;
  }

  s_frame = (uint8_t *)heap_caps_malloc(TFT_FRAME_BYTES, MALLOC_CAP_DMA);
  if (s_frame == NULL)
  {
    BSP_LOGE(TAG, "failed to allocate %u-byte DMA frame buffer",
             (unsigned)TFT_FRAME_BYTES);
    return 1u;
  }

  (void)tft_hardware_reset();

  if (tft_panel_init() != 0u)
  {
    BSP_LOGE(TAG, "GC9A01 init sequence failed");
    return 1u;
  }

  s_inited = 1u;

  if (bsp_tft_fill(0x0000u) != 0u)
  {
    BSP_LOGE(TAG, "initial black frame failed");
    s_inited = 0u;
    return 1u;
  }

  bsp_tft_backlight(1u);

  BSP_LOGI(TAG, "GC9A01 240x240 ready: SCLK=%d MOSI=%d CS=%d DC=%d RST=%d BLK=%d, SPI=%u MHz, MADCTL=0x%02X",
           (int)TFT_PIN_SCLK, (int)TFT_PIN_MOSI, (int)TFT_PIN_CS,
           (int)TFT_PIN_DC, (int)TFT_PIN_RST, (int)TFT_PIN_BLK,
           (unsigned)(TFT_SPI_HZ / 1000000), (unsigned)TFT_MADCTL);

  return 0u;
}

void bsp_tft_backlight(uint8_t on)
{
  (void)gpio_set_level(TFT_PIN_BLK, (on != 0u) ? 1 : 0);
}

uint8_t bsp_tft_fill(uint16_t rgb565)
{
  size_t i;
  uint8_t hi = (uint8_t)(rgb565 >> 8);
  uint8_t lo = (uint8_t)(rgb565 & 0xFFu);

  if ((s_inited == 0u) || (s_frame == NULL))
  {
    return 1u;
  }

  for (i = 0; i < ((size_t)BSP_TFT_WIDTH * BSP_TFT_HEIGHT); i++)
  {
    s_frame[i * 2u] = hi;
    s_frame[i * 2u + 1u] = lo;
  }

  if (tft_set_window(0, 0, BSP_TFT_WIDTH, BSP_TFT_HEIGHT) != 0u)
  {
    return 1u;
  }

  return tft_blit_frame();
}

uint8_t bsp_tft_show_image(uint8_t index)
{
  const uint8_t *src;

  if ((s_inited == 0u) || (s_frame == NULL))
  {
    return 1u;
  }

  if (index == 0u)
  {
    src = tft_img_01_rgb565;
  }
  else if (index == 1u)
  {
    src = tft_img_02_rgb565;
  }
  else
  {
    BSP_LOGW(TAG, "image index %u out of range", (unsigned)index);
    return 1u;
  }

  memcpy(s_frame, src, TFT_FRAME_BYTES);

  if (tft_set_window(0, 0, BSP_TFT_WIDTH, BSP_TFT_HEIGHT) != 0u)
  {
    return 1u;
  }

  return tft_blit_frame();
}
