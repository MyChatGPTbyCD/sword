/**
  ******************************************************************************
  * @file    app_light.c
  * @brief   灯效渲染实现（纯整型，无浮点）
  ******************************************************************************
  */

#include "app_light.h"
#include "bsp_config.h"
#include "bsp_ws2812.h"

#include <stdlib.h>

uint8_t  g_fx_current     = FX_IDLE;
int8_t   g_fx_dir         = 0;
uint16_t g_fx_elapsed_ms  = 0;
uint32_t g_fx_commit_drop = 0;

static uint32_t s_start;        /* 当前灯效起始时刻 */
static uint32_t s_last_render;  /* 上一次渲染时刻 */
static uint8_t  s_need_render;  /* 有变化，下一拍必须渲染 */

/* 各灯效的持续时间 */
static uint16_t fx_duration(uint8_t fx)
{
  switch (fx)
  {
    case FX_THRUST: return FX_THRUST_MS;
    case FX_CLOUD:  return FX_CLOUD_MS;
    case FX_LIFT:   return FX_LIFT_MS;
    default:        return 0;
  }
}

/* 按 0..255 的比例缩放写入某个位置 */
static void set_pos_scaled(uint8_t p, uint8_t r, uint8_t g, uint8_t b, uint16_t scale)
{
  bsp_ws2812_set_pos(p,
                     (uint8_t)(((uint16_t)r * scale) >> 8),
                     (uint8_t)(((uint16_t)g * scale) >> 8),
                     (uint8_t)(((uint16_t)b * scale) >> 8));
}

/* 所有灯效的公共底光：别让剑完全黑掉，留住"呼吸感" */
static void fill_base(void)
{
  uint8_t p;
  for (p = 0; p < BLADE_POS_NUM; p++)
  {
    set_pos_scaled(p, FX_COLOR_IDLE_R, FX_COLOR_IDLE_G, FX_COLOR_IDLE_B, 22);
  }
}

/* -------------------------------------------------------------------------- */

static void render_idle(uint32_t now_ms)
{
  uint8_t  p;
  uint32_t phase = (now_ms - s_start) % FX_BREATH_MS;
  uint32_t half  = FX_BREATH_MS / 2u;
  uint16_t v;

  /* 三角波 0 -> 255 -> 0，纯整数 */
  if (phase < half)
  {
    v = (uint16_t)((phase * 255u) / half);
  }
  else
  {
    v = (uint16_t)(((FX_BREATH_MS - phase) * 255u) / half);
  }

  /* 最低留 30，别让呼吸完全熄掉 */
  v = (uint16_t)(30u + (v * 225u) / 255u);

  for (p = 0; p < BLADE_POS_NUM; p++)
  {
    set_pos_scaled(p, FX_COLOR_IDLE_R, FX_COLOR_IDLE_G, FX_COLOR_IDLE_B, v);
  }
}

/* 灯效的时间包络：前 12% 快速起，后 35% 收回，中间满。
 * 作用：单颗灯珠测试时所有位置会被「取最大值」合并成一颗，
 * 有了包络才能看出"起了/落了"，而不是一个恒定亮度。 */
static uint16_t fx_env(uint16_t t, uint16_t dur)
{
  uint32_t a = ((uint32_t)dur * 12u) / 100u;   /* 起振 */
  uint32_t r = ((uint32_t)dur * 35u) / 100u;   /* 收尾 */

  if (a == 0u) { a = 1u; }
  if (r == 0u) { r = 1u; }

  if (t < a)
  {
    return (uint16_t)(((uint32_t)t * 255u) / a);
  }
  if (t > (uint16_t)(dur - r))
  {
    return (uint16_t)(((uint32_t)(dur - t) * 255u) / r);
  }
  return 255u;
}

static void render_thrust(uint16_t t)
{
  uint8_t  p;
  /* 255 一路衰减到 55：短促一闪然后收掉 */
  uint16_t scale = (uint16_t)(255u - ((uint32_t)t * 200u) / FX_THRUST_MS);

  /* 全剑白爆闪。这里**故意不加剑尖静态高光**：
   * 单颗灯模式下所有位置取最大值合并，加静态高光会把衰减压平。 */
  for (p = 0; p < BLADE_POS_NUM; p++)
  {
    set_pos_scaled(p, FX_COLOR_THRUST_R, FX_COLOR_THRUST_G, FX_COLOR_THRUST_B, scale);
  }
}

static void render_cloud(uint16_t t, int8_t dir)
{
  uint8_t  p;
  uint16_t scale;
  uint16_t env;
  int32_t  center;       /* 色块中心的"浮点"位置，放大 16 倍避免除法丢精度 */
  uint32_t prog;

  fill_base();

  prog = ((uint32_t)t << 4) / FX_CLOUD_MS;                 /* 0 -> 16 */
  center = (int32_t)(prog * (BLADE_POS_NUM - 1u)) / 16;    /* 0 -> 21 */

  if (dir < 0)
  {
    center = (int32_t)(BLADE_POS_NUM - 1u) - center;
  }

  env = fx_env(t, FX_CLOUD_MS);

  for (p = 0; p < BLADE_POS_NUM; p++)
  {
    int32_t d = (int32_t)p - center;
    if (d < 0)
    {
      d = -d;
    }

    if (d < 5)
    {
      /* 每远一格暗 52，中心 255，再乘时间包络 */
      scale = (uint16_t)(((255 - d * 52) * (int32_t)env) / 255);
      set_pos_scaled(p, FX_COLOR_CLOUD_R, FX_COLOR_CLOUD_G, FX_COLOR_CLOUD_B, scale);
    }
  }
}

static void render_lift(uint16_t t)
{
  uint8_t  p;
  uint32_t prog;
  int32_t  head;
  uint16_t env;
  const int32_t flow_len = 12;

  fill_base();

  prog = ((uint32_t)t << 4) / FX_LIFT_MS;                        /* 0 -> 16 */
  /* 头部从"剑柄前 12 格"一路跑到"剑尖之外"，整段彗星贯穿剑身 */
  head = (int32_t)(prog * (uint32_t)(BLADE_POS_NUM + (uint32_t)flow_len)) / 16
         - flow_len;

  env = fx_env(t, FX_LIFT_MS);

  for (p = 0; p < BLADE_POS_NUM; p++)
  {
    int32_t d = head - (int32_t)p;      /* d=0 头部（白），d 越大越靠尾（红）*/

    if ((d >= 0) && (d < flow_len))
    {
      /* 尾部是红，头部抬到"粉白"(255,200,200)。
       * 不抬到纯白是为了单颗灯测试时能和「刺」的白闪一眼区分开。 */
      uint16_t factor = (uint16_t)(((flow_len - 1 - d) * 255) / (flow_len - 1));
      uint16_t gg     = (uint16_t)(FX_COLOR_LIFT_G +
                        (((200u - (uint16_t)FX_COLOR_LIFT_G) * factor) / 255u));

      set_pos_scaled(p, FX_COLOR_LIFT_R, (uint8_t)gg, (uint8_t)gg, env);
    }
  }
}

/* -------------------------------------------------------------------------- */

void app_light_init(void)
{
  uint32_t now = 0;

  g_fx_current    = FX_IDLE;
  g_fx_dir        = 0;
  g_fx_elapsed_ms = 0;
  g_fx_commit_drop = 0;

  s_start      = now;
  s_last_render = 0;
  s_need_render = 1;

  bsp_ws2812_clear();
}

void app_light_play(uint8_t fx, int8_t dir, uint32_t now_ms)
{
  if (fx == FX_IDLE)
  {
    return;
  }

  g_fx_current = fx;
  g_fx_dir     = dir;
  s_start      = now_ms;
  s_need_render = 1;
}

void app_light_tick(uint32_t now_ms)
{
  uint16_t t;

  /* 限流：不到渲染周期就直接返回，主循环可以放心高频调用 */
  if (!s_need_render &&
      ((uint32_t)(now_ms - s_last_render) < FX_RENDER_PERIOD_MS))
  {
    return;
  }
  s_last_render = now_ms;
  s_need_render = 0;

  /* 灯效播完了就回待机呼吸 */
  if (g_fx_current != FX_IDLE)
  {
    if ((uint32_t)(now_ms - s_start) >= fx_duration(g_fx_current))
    {
      g_fx_current = FX_IDLE;
      g_fx_dir     = 0;
      s_start      = now_ms;
    }
  }

  t = (uint16_t)((uint32_t)(now_ms - s_start) & 0xFFFFu);
  g_fx_elapsed_ms = t;

  switch (g_fx_current)
  {
    case FX_THRUST:
      render_thrust((t > FX_THRUST_MS) ? FX_THRUST_MS : t);
      break;

    case FX_CLOUD:
      render_cloud((t > FX_CLOUD_MS) ? FX_CLOUD_MS : t, g_fx_dir);
      break;

    case FX_LIFT:
      render_lift((t > FX_LIFT_MS) ? FX_LIFT_MS : t);
      break;

    case FX_IDLE:
    default:
      render_idle(now_ms);
      break;
  }

  if (!bsp_ws2812_commit())
  {
    g_fx_commit_drop++;
  }
}
