/**
  ******************************************************************************
  * @file    bsp_ws2812.c
  * @brief   WS2812B 驱动实现（ESP32-S3 / RMT）
  *
  *  ---- 和 ARM 版的对应关系 ----
  *    ARM: TIM3 + DMA 逐槽写占空比，72MHz/90 = 800kHz，1 槽 = 1.25us
  *    ESP: RMT 外设直接把「一个 bit」描述成 (高电平 duration, 低电平 duration)
  *         两段，硬件按 20MHz 分辨率精确输出，比 PWM+DMA 拼槽干净得多。
  *
  *  ---- 时序 ----
  *    RMT 分辨率 20MHz -> 1 tick = 50ns，下面四个时长都是 50ns 的整数倍：
  *      bit0 = 高 400ns + 低 850ns
  *      bit1 = 高 800ns + 低 450ns
  *    两者相加都是 1250ns，正好是 WS2812B 的标准位周期 1.25us。
  *
  *  ---- 数据顺序 ----
  *    WS2812B 是 GRB、每字节高位在前。bytes_encoder 设 msb_first=1，
  *    所以只要把缓冲按 G,R,B,G,R,B... 排好就行。
  ******************************************************************************
  */

#include "bsp_ws2812.h"
#include "bsp_config.h"
#include "bsp_time.h"

#include "driver/rmt_tx.h"
#include "esp_log.h"

#define WS2812_RAW_NONE        0xFFFFu
#define WS2812_MAP_INVALID     0xFFu    /* 位置映射表里的"这一侧没有灯" */

/* ns -> RMT tick（分辨率 20MHz：1 tick = 50ns）*/
#define WS2812_NS_TO_TICKS(ns) \
  ((uint16_t)(((uint32_t)(ns) * (uint32_t)(WS2812_RMT_RES_HZ / 1000000u)) / 1000u))

static const char *TAG = "ws2812";

/* 物理 LED 缓冲（存 RGB，打包时再换成 GRB）*/
static uint8_t s_led_rgb[WS2812_LED_NUM][3];

/* 剑身位置缓冲：0 = 剑柄，BLADE_POS_NUM-1 = 剑尖 */
static uint8_t s_pos_rgb[BLADE_POS_NUM][3];

/* 位置 -> 物理下标 映射表
 *   s_map[0][p] = 左侧下标
 *   s_map[1][p] = 右侧下标（尖->柄，长度不足一侧按比例拉伸）*/
static uint8_t s_map[2][BLADE_POS_NUM];

/* 真正发给 RMT 的字节流：每颗 3 字节 GRB */
static uint8_t s_tx[WS2812_LED_NUM * 3];

static rmt_channel_handle_t s_chan = NULL;
static rmt_encoder_handle_t s_enc  = NULL;
static uint16_t s_raw_idx = WS2812_RAW_NONE;   /* 自检用：只亮这一颗物理灯 */

uint16_t g_ws2812_timeout_recover = 0;

/* -------------------------------------------------------------------------- */

static void ws2812_build_map(void)
{
  uint8_t p;

  for (p = 0; p < BLADE_POS_NUM; p++)
  {
#if (WS2812_LAYOUT == WS2812_LAYOUT_U41)
    /* 左侧：LED[0..21] 就是 柄->尖，位置即下标 */
    s_map[0][p] = (uint8_t)p;

    /* 右侧：LED[22..40] 是 尖->柄，颗数和左侧不同，按比例拉伸
     * 尖(p=21) -> LED 22；柄(p=0) -> LED 40 */
    s_map[1][p] = (uint8_t)(WS2812_LEFT_NUM +
                   (((uint32_t)(BLADE_POS_NUM - 1u - p) * (WS2812_RIGHT_NUM - 1u)
                     + (BLADE_POS_NUM - 1u) / 2u) / (BLADE_POS_NUM - 1u)));
#else
    /* 直线：22 个位置均匀铺到 LED[0..N-1]。
     * N = 1 时所有位置都落到 0 号，靠 scatter 的「取最大值」合并，
     * 于是这一颗灯就成了整条剑身的亮度表 —— 光块扫到哪它最亮。 */
    s_map[0][p] = (uint8_t)(((uint32_t)p * (WS2812_LED_NUM - 1u)
                             + (BLADE_POS_NUM - 1u) / 2u) / (BLADE_POS_NUM - 1u));
    s_map[1][p] = WS2812_MAP_INVALID;
#endif
  }
}

static void ws2812_clear_leds(void)
{
  uint16_t i;

  for (i = 0; i < WS2812_LED_NUM; i++)
  {
    s_led_rgb[i][0] = 0;
    s_led_rgb[i][1] = 0;
    s_led_rgb[i][2] = 0;
  }
}

/* 把一颗灯珠的颜色"叠加"上去：同色通道取最大值。
 * 多个位置映射到同一颗灯珠时用这个合并，不会被后写的覆盖掉，
 * 单颗灯测试时表现为"整条剑身里最亮的那一点"。 */
static void ws2812_put_max(uint8_t idx, const uint8_t *rgb)
{
  if (idx >= WS2812_LED_NUM)
  {
    return;
  }
  if (rgb[0] > s_led_rgb[idx][0]) { s_led_rgb[idx][0] = rgb[0]; }
  if (rgb[1] > s_led_rgb[idx][1]) { s_led_rgb[idx][1] = rgb[1]; }
  if (rgb[2] > s_led_rgb[idx][2]) { s_led_rgb[idx][2] = rgb[2]; }
}

/* 把位置缓冲（或 raw 单颗）摊到物理 LED 缓冲上 */
static void ws2812_scatter(void)
{
  uint8_t p;

  ws2812_clear_leds();

  if (s_raw_idx != WS2812_RAW_NONE)
  {
    /* 自检模式：只亮指定的那一颗物理灯 */
    if (s_raw_idx < WS2812_LED_NUM)
    {
      s_led_rgb[s_raw_idx][0] = s_pos_rgb[0][0];
      s_led_rgb[s_raw_idx][1] = s_pos_rgb[0][1];
      s_led_rgb[s_raw_idx][2] = s_pos_rgb[0][2];
    }
    return;
  }

  for (p = 0; p < BLADE_POS_NUM; p++)
  {
    ws2812_put_max(s_map[0][p], s_pos_rgb[p]);
    ws2812_put_max(s_map[1][p], s_pos_rgb[p]);
  }
}

/* 按 GRB 顺序打包成字节流。cap 是这一帧的亮度上限（0..255）。
 * 正常渲染走 ws2812_pack() = WS2812_MAX_BRIGHTNESS；
 * 台架流水灯只亮几颗，可以单独用更高的 cap（见 ws2812_probe_flow_step）。 */
static void ws2812_pack_cap(uint8_t cap)
{
  uint16_t i;
  uint8_t *w = s_tx;

  for (i = 0; i < WS2812_LED_NUM; i++)
  {
    /* 亮度限幅（这一步是唯一压电流的地方）*/
    uint8_t g = (uint8_t)(((uint16_t)s_led_rgb[i][1] * cap) / 255u);
    uint8_t r = (uint8_t)(((uint16_t)s_led_rgb[i][0] * cap) / 255u);
    uint8_t b = (uint8_t)(((uint16_t)s_led_rgb[i][2] * cap) / 255u);

    *w++ = g;     /* WS2812B 是 GRB，不是 RGB */
    *w++ = r;
    *w++ = b;
  }
}

static void ws2812_pack(void)
{
  ws2812_pack_cap(WS2812_MAX_BRIGHTNESS);
}

/* -------------------------------------------------------------------------- */

void bsp_ws2812_init(void)
{
  rmt_tx_channel_config_t chan_cfg;
  rmt_bytes_encoder_config_t enc_cfg;

  s_raw_idx = WS2812_RAW_NONE;
  g_ws2812_timeout_recover = 0;

  ws2812_build_map();
  bsp_ws2812_clear();
  ws2812_scatter();
  ws2812_pack();

  if (s_chan != NULL)
  {
    return;                     /* 已经初始化过 */
  }

  chan_cfg = (rmt_tx_channel_config_t){
    .gpio_num          = WS2812_GPIO,
    .clk_src           = RMT_CLK_SRC_DEFAULT,
    .resolution_hz     = WS2812_RMT_RES_HZ,
    .mem_block_symbols = 64,
    .trans_queue_depth = 4,
    .flags.with_dma    = true,
  };

  if (rmt_new_tx_channel(&chan_cfg, &s_chan) != ESP_OK)
  {
    /* DMA 通道可能被别的东西占了（摄像头/SD 都会抢），退回普通中断搬运模式。
     * 41 颗以内都能正常刷；几千颗才必须 DMA。 */
    ESP_LOGW(TAG, "RMT with DMA failed, falling back to non-DMA");
    chan_cfg.flags.with_dma    = false;
    chan_cfg.mem_block_symbols = 48;
    if (rmt_new_tx_channel(&chan_cfg, &s_chan) != ESP_OK)
    {
      ESP_LOGE(TAG, "rmt_new_tx_channel failed (GPIO=%d)", WS2812_GPIO);
      s_chan = NULL;
      return;
    }
  }

  enc_cfg = (rmt_bytes_encoder_config_t){
    .bit0 = {
      .level0    = 1,
      .duration0 = WS2812_NS_TO_TICKS(WS2812_T0H_NS),
      .level1    = 0,
      .duration1 = WS2812_NS_TO_TICKS(WS2812_T0L_NS),
    },
    .bit1 = {
      .level0    = 1,
      .duration0 = WS2812_NS_TO_TICKS(WS2812_T1H_NS),
      .level1    = 0,
      .duration1 = WS2812_NS_TO_TICKS(WS2812_T1L_NS),
    },
    .flags.msb_first = 1,
  };

  if (rmt_new_bytes_encoder(&enc_cfg, &s_enc) != ESP_OK)
  {
    ESP_LOGE(TAG, "rmt_new_bytes_encoder failed");
    s_enc = NULL;
    return;
  }

  if (rmt_enable(s_chan) != ESP_OK)
  {
    ESP_LOGE(TAG, "rmt_enable failed");
  }

  ESP_LOGI(TAG, "init ok: %d LED(s) on GPIO%d, T0H=%uns T1H=%uns",
           WS2812_LED_NUM, WS2812_GPIO,
           (unsigned)WS2812_T0H_NS, (unsigned)WS2812_T1H_NS);
}

/* -------------------------------------------------------------------------- */

void bsp_ws2812_set_pos(uint8_t pos, uint8_t r, uint8_t g, uint8_t b)
{
  if (pos >= BLADE_POS_NUM)
  {
    return;
  }
  s_pos_rgb[pos][0] = r;
  s_pos_rgb[pos][1] = g;
  s_pos_rgb[pos][2] = b;
}

void bsp_ws2812_fill(uint8_t r, uint8_t g, uint8_t b)
{
  uint8_t p;

  for (p = 0; p < BLADE_POS_NUM; p++)
  {
    bsp_ws2812_set_pos(p, r, g, b);
  }
}

void bsp_ws2812_clear(void)
{
  bsp_ws2812_fill(0, 0, 0);
}

void bsp_ws2812_set_led_raw(uint16_t idx, uint8_t r, uint8_t g, uint8_t b)
{
  s_raw_idx = (idx < WS2812_LED_NUM) ? idx : WS2812_RAW_NONE;

  /* raw 模式复用 pos[0] 当颜色寄存器，仅自检用，别在正常流程里用它上色 */
  s_pos_rgb[0][0] = r;
  s_pos_rgb[0][1] = g;
  s_pos_rgb[0][2] = b;
}

void bsp_ws2812_exit_raw(void)
{
  s_raw_idx = WS2812_RAW_NONE;
}

uint8_t bsp_ws2812_is_busy(void)
{
  /* ESP32 版是同步发送，commit() 返回时一定发完了 */
  return 0u;
}

/* 把 s_tx 里已经打包好的字节流交给 RMT 发出去（同步等完成 + 帧尾复位）。
 * 从 commit() 里拆出来，是为了让探灯模式能绕开「位置→物理灯」的散射。 */
static uint8_t ws2812_tx(void)
{
  rmt_transmit_config_t tx_cfg;

  if ((s_chan == NULL) || (s_enc == NULL))
  {
    return 0u;
  }

  tx_cfg = (rmt_transmit_config_t){
    .loop_count = 0,
  };

  if (rmt_transmit(s_chan, s_enc, s_tx, sizeof(s_tx), &tx_cfg) != ESP_OK)
  {
    g_ws2812_timeout_recover++;
    return 0u;
  }

  if (rmt_tx_wait_all_done(s_chan, WS2812_TX_TIMEOUT_MS) != ESP_OK)
  {
    /* 卡住就丢掉这一帧，绝不让 led 任务永久挂死 */
    g_ws2812_timeout_recover++;
    return 0u;
  }

  /* 帧尾复位：RMT 发完线就拉低了，这里再保证 >50us 才允许下一帧，
   * 否则连续两帧会被灯珠当成同一帧的后半截。 */
  bsp_time_delay_us(WS2812_RESET_US);

  return 1u;
}

uint8_t bsp_ws2812_commit(void)
{
  if ((s_chan == NULL) || (s_enc == NULL))
  {
    return 0u;
  }

  ws2812_scatter();
  ws2812_pack();

  return ws2812_tx();
}

/* 台架探灯模式：首=红 / 中=绿 / 尾=蓝，其余全灭。
 * 不走 scatter —— 那套是「剑身位置 → 物理灯珠」的映射，探灯就是要直接点物理下标。 */
void bsp_ws2812_probe_three(void)
{
  uint16_t last = (WS2812_LED_NUM > 0) ? (uint16_t)(WS2812_LED_NUM - 1) : 0u;
  uint16_t mid  = (uint16_t)(last / 2u);

  ws2812_clear_leds();

  if (last == 0u)
  {
    s_led_rgb[0][0] = 255;          /* 只有一颗：红 */
  }
  else
  {
    s_led_rgb[0][0]    = 255;       /* 首：红 */
    s_led_rgb[last][2] = 255;       /* 尾：蓝 */
    if ((mid != 0u) && (mid != last))
    {
      s_led_rgb[mid][1] = 255;      /* 中：绿 */
    }
  }

  ws2812_pack();                    /* 亮度上限在这一步统一压下去 */

  if (ws2812_tx() == 0u)
  {
    ESP_LOGE(TAG, "probe3: transmit failed");
    return;
  }

  ESP_LOGI(TAG, "probe3: LED0=RED, LED%u=GREEN, LED%u=BLUE, others off "
                "(total %u, brightness cap %u)",
           (unsigned)mid, (unsigned)last, (unsigned)WS2812_LED_NUM,
           (unsigned)WS2812_MAX_BRIGHTNESS);
}

/* 流水灯自检：一个带尾迹的光点在 LED 0..N-1 上走，每跑完一圈换一个颜色
 * （红→绿→蓝，三圈把每颗灯的 R/G/B 三个通道都点亮一次）。
 * step 由调用方每次 +1，函数自己取模，加到多大都行。
 * 返回 1 = 这一帧发出去了。 */
uint8_t bsp_ws2812_probe_flow_step(uint32_t step)
{
  uint16_t head;
  uint16_t k;
  uint8_t  cr, cg, cb;

  head = (uint16_t)(step % (uint32_t)WS2812_LED_NUM);

  switch ((step / (uint32_t)WS2812_LED_NUM) % 3u)
  {
    case 0u:  cr = 255; cg = 0;   cb = 0;   break;      /* 红 */
    case 1u:  cr = 0;   cg = 255; cb = 0;   break;      /* 绿 */
    default:  cr = 0;   cg = 0;   cb = 255; break;      /* 蓝 */
  }

  ws2812_clear_leds();

  for (k = 0; k < (uint16_t)WS2812_PROBE_FLOW_TAIL; k++)
  {
    uint16_t idx = (uint16_t)((head + (uint16_t)WS2812_LED_NUM - k) %
                              (uint16_t)WS2812_LED_NUM);
    uint8_t  v   = (uint8_t)(255u >> k);               /* 尾迹越往后越暗 */

    s_led_rgb[idx][0] = (uint8_t)(((uint16_t)cr * v) / 255u);
    s_led_rgb[idx][1] = (uint8_t)(((uint16_t)cg * v) / 255u);
    s_led_rgb[idx][2] = (uint8_t)(((uint16_t)cb * v) / 255u);
  }

  ws2812_pack_cap(WS2812_PROBE_FLOW_BRIGHTNESS);

  return ws2812_tx();
}

void bsp_ws2812_selftest(void)
{
#if WS2812_SELFTEST_ENABLE
  uint16_t i;

  /* 逐颗点亮：哪颗不亮就是虚焊/接反/方向不对，一眼定位。
   * 只有一两颗的时候步进时间拉长，否则 25ms 一闪根本看不见。 */
  for (i = 0; i < WS2812_LED_NUM; i++)
  {
    bsp_ws2812_set_led_raw(i, 0, 120, 0);   /* 绿色，省电且一眼能看清 */
    (void)bsp_ws2812_commit();
    bsp_time_delay_ms((WS2812_LED_NUM <= 2u) ? 300u : WS2812_SELFTEST_STEP_MS);
  }

  bsp_ws2812_exit_raw();
  bsp_ws2812_clear();
  (void)bsp_ws2812_commit();
  bsp_time_delay_ms(30);
#endif
}
