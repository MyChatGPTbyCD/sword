/**
  ******************************************************************************
  * @file    bsp_ws2812.c
  * @brief   WS2812B 驱动实现（41 颗 / TIM3_CH1 / DMA1_Channel6）
  *
  *  时序：TIM3 PSC=0 ARR=89 -> 72MHz/90 = 800kHz，1 槽 = 1.25us
  *        数据 0 = 29 槽(0.36us)，数据 1 = 58 槽(0.72us)
  *  数据宽度：DMA 内存侧配的是 WORD(32 位)，所以缓冲必须是 uint32_t（SWD-0005）
  *  重复启动：每次 Start_DMA 前先 Stop_DMA（SWD-0006）
  ******************************************************************************
  */

#include "bsp_ws2812.h"
#include "bsp_config.h"
#include "bsp_time.h"
#include "tim.h"

#define WS2812_SLOTS_PER_LED   24u
/* 一帧的槽数：41*24 + 50 = 1034。写成纯整型常量表达式，C90 下也稳 */
#define WS2812_PWM_LEN         (WS2812_LED_NUM * (int)WS2812_SLOTS_PER_LED + WS2812_RESET_SLOTS)
#define WS2812_RAW_NONE        0xFFFFu
#define WS2812_MAP_INVALID     0xFFu    /* 位置映射表里的"这一侧没有灯" */

/* 物理 LED 缓冲（GRB 由 commit 时组装，这里存 RGB）*/
static uint8_t  s_led_rgb[WS2812_LED_NUM][3];

/* 剑身位置缓冲：0 = 剑柄，BLADE_POS_NUM-1 = 剑尖 */
static uint8_t  s_pos_rgb[BLADE_POS_NUM][3];

/* 位置 -> 物理下标 的映射表，init 时算一次
 *   s_map[0][p] = 左侧下标（p 直接对应）
 *   s_map[1][p] = 右侧下标（尖->柄，长度不足一侧按比例拉伸）*/
static uint8_t  s_map[2][BLADE_POS_NUM];

/* DMA 波形缓冲。必须是 uint32_t：CubeMX 里 DMA Memory Data Width = Word */
static uint32_t s_pwm[WS2812_PWM_LEN];

static volatile uint8_t s_busy;        /* 1 = 上一帧 DMA 还在跑 */
static uint32_t s_busy_since;          /* 进入 busy 的时刻，用于兜底超时 */
static uint16_t s_raw_idx = WS2812_RAW_NONE;   /* 自检用：只亮这一颗物理灯 */

/* 兜底：一帧 1.29ms，超过 6ms 还 busy 只可能是完成回调没进来。
 * 这时强制解锁，宁可丢一帧也不能让灯效永久卡死。 */
#define WS2812_BUSY_TIMEOUT_MS   6u

uint16_t g_ws2812_timeout_recover = 0;         /* 超时兜底触发次数，调试用 */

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

/* 按 GRB 顺序、高位在前，把物理 LED 缓冲打成 PWM 波形 */
static void ws2812_build_waveform(void)
{
  uint32_t *w = s_pwm;
  uint16_t i;
  uint8_t  c, bit;

  for (i = 0; i < WS2812_LED_NUM; i++)
  {
    /* 全局亮度限幅（这一步是唯一压电流的地方）*/
    uint8_t g = (uint8_t)(((uint16_t)s_led_rgb[i][1] * WS2812_MAX_BRIGHTNESS) / 255u);
    uint8_t r = (uint8_t)(((uint16_t)s_led_rgb[i][0] * WS2812_MAX_BRIGHTNESS) / 255u);
    uint8_t b = (uint8_t)(((uint16_t)s_led_rgb[i][2] * WS2812_MAX_BRIGHTNESS) / 255u);
    uint8_t grb[3];

    grb[0] = g;   /* WS2812B 是 GRB，不是 RGB */
    grb[1] = r;
    grb[2] = b;

    for (c = 0; c < 3u; c++)
    {
      for (bit = 0; bit < 8u; bit++)
      {
        *w++ = (grb[c] & (uint8_t)(0x80u >> bit)) ? WS2812_T1H_SLOTS : WS2812_T0H_SLOTS;
      }
    }
  }

  /* 帧尾复位低电平 */
  for (i = 0; i < WS2812_RESET_SLOTS; i++)
  {
    *w++ = 0;
  }
}

/* -------------------------------------------------------------------------- */

void bsp_ws2812_init(void)
{
  s_busy        = 0;
  s_busy_since  = 0;
  s_raw_idx     = WS2812_RAW_NONE;
  g_ws2812_timeout_recover = 0;
  ws2812_build_map();
  bsp_ws2812_clear();
  ws2812_build_waveform();
}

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
  return s_busy;
}

uint8_t bsp_ws2812_commit(void)
{
  if (s_busy)
  {
    if ((uint32_t)(bsp_time_ms() - s_busy_since) < WS2812_BUSY_TIMEOUT_MS)
    {
      return 0;                   /* 上一帧没发完，这一帧直接丢，绝不阻塞 */
    }
    /* 完成回调没来，强制解锁（宁可丢一帧，不能永久卡死）*/
    s_busy = 0;
    g_ws2812_timeout_recover++;
  }

  ws2812_scatter();
  ws2812_build_waveform();

  s_busy       = 1;
  s_busy_since = bsp_time_ms();

  /* 强停上一次的 DMA，否则第二次 Start 会 HAL_BUSY（SWD-0006）*/
  (void)HAL_TIM_PWM_Stop_DMA(&htim3, TIM_CHANNEL_1);

  if (HAL_TIM_PWM_Start_DMA(&htim3, TIM_CHANNEL_1, s_pwm, WS2812_PWM_LEN) != HAL_OK)
  {
    s_busy = 0;
    return 0;
  }
  return 1;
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
    while (!bsp_ws2812_commit())
    {
      bsp_time_delay_ms(2);
    }
    bsp_time_delay_ms((WS2812_LED_NUM <= 2) ? 300u : WS2812_SELFTEST_STEP_MS);
  }

  bsp_ws2812_exit_raw();
  bsp_ws2812_clear();
  while (!bsp_ws2812_commit())
  {
    bsp_time_delay_ms(1);
  }
  bsp_time_delay_ms(30);
#endif
}

/* DMA 传输完成回调：只置标志位（SWD-0014），运算留给主循环 */
void HAL_TIM_PWM_PulseFinishedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM3)
  {
    s_busy = 0;
  }
}
