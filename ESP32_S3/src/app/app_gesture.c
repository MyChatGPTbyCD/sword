/**
  ******************************************************************************
  * @file    app_gesture.c
  * @brief   动作识别实现
  *
  *  三招的物理本质（这就是为什么它们几乎不会互相抢）：
  *
 *    刺：不转，纯沿剑身向前送    -> 动态加速度沿 blade 爆一下
  *    云：剑身在水平面内移动      -> 剑尖线速度的**水平**分量占主导
  *    撩：剑尖向上走              -> 剑尖线速度的**竖直向上**分量占主导
  *
  *  「余量」体现在两个 ratio 标定量上（CLOUD_HORIZ_RATIO / LIFT_VERT_RATIO）：
  *  只要方向占比过线就算，不要求动作标准。云和撩的 ratio 天然互斥，
  *  所以不会同时成立。
  ******************************************************************************
  */

#include "app_gesture.h"
#include "app_event.h"
#include "app_imu.h"
#include "bsp_config.h"

#include <math.h>

/* ---------------- 调试全局 ---------------- */
float    g_gest_feat_thrust = 0.0f;
float    g_gest_feat_cloud  = 0.0f;
float    g_gest_feat_lift   = 0.0f;
uint8_t  g_gest_hit_thrust  = 0;
uint8_t  g_gest_hit_cloud   = 0;
uint8_t  g_gest_hit_lift    = 0;
uint8_t  g_gest_last_id     = GEST_NONE;
int8_t   g_gest_last_dir    = 0;
uint32_t g_gest_fire_count  = 0;
uint8_t  g_gest_armed       = 0;

/* ---------------- 内部状态 ---------------- */
static uint32_t s_t0;                              /* 本次上电的起点 */
static uint32_t s_last_fire[GEST_CHOP + 1];        /* 每招各自的冷却时间戳 */
static uint8_t  s_cand;                            /* 当前候选动作 */
static uint8_t  s_cand_cnt;                        /* 候选连续达标拍数 */

/* -------------------------------------------------------------------------- */

static float dot3(const float *a, const float *b)
{
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

void app_gesture_init(uint32_t now_ms)
{
  uint8_t i;

  s_t0       = now_ms;
  s_cand     = GEST_NONE;
  s_cand_cnt = 0;

  for (i = 0; i <= GEST_CHOP; i++)
  {
    /* 减掉冷却期，保证刚上电就能触发 */
    s_last_fire[i] = now_ms - GEST_COOLDOWN_MS;
  }

  g_gest_feat_thrust = 0.0f;
  g_gest_feat_cloud  = 0.0f;
  g_gest_feat_lift   = 0.0f;
  g_gest_hit_thrust  = 0;
  g_gest_hit_cloud   = 0;
  g_gest_hit_lift    = 0;
  g_gest_last_id     = GEST_NONE;
  g_gest_last_dir    = 0;
  g_gest_fire_count  = 0;
  g_gest_armed       = 0;
}

/* -------------------------------------------------------------------------- */

void app_gesture_update(uint32_t now_ms)
{
  float   best = 0.0f;
  uint8_t cand = GEST_NONE;
  int8_t  dir  = 0;
  gest_event_t ev;

  /* 0) 上电静默期：防止开机手持晃动被当成动作（就是需求里的 0.8s 防误触）*/
  if (!g_gest_armed)
  {
    if ((uint32_t)(now_ms - s_t0) < GEST_ARM_DELAY_MS)
    {
      return;
    }
    g_gest_armed = 1;
  }

  if (!g_imu.valid)
  {
    return;
  }

  /* 1) 刺 --------------------------------------------------------------- */
  g_gest_feat_thrust = 0.0f;
  g_gest_hit_thrust  = 0;
  if ((fabsf(g_imu.tilt) < THRUST_LEVEL_TOL) &&
      (g_imu.omega_perp_mag < THRUST_STEADY_DPS))
  {
    g_gest_feat_thrust = fabsf(g_imu.acc_dyn_along_blade) / THRUST_ACC_TH_G;

    if (g_gest_feat_thrust >= 1.0f)
    {
      g_gest_hit_thrust = 1;
      best = g_gest_feat_thrust;
      cand = GEST_THRUST;
      dir  = (g_imu.acc_dyn_along_blade >= 0.0f) ? 1 : -1;
    }
  }

  /* 2) 云：剑尖线速度以水平分量为主 ------------------------------------- */
  g_gest_feat_cloud = 0.0f;
  g_gest_hit_cloud  = 0;
  if ((g_imu.tipv_mag > 1.0f) && (fabsf(g_imu.tilt) < CLOUD_TILT_TOL))
  {
    float ratio = g_imu.tipv_horiz / g_imu.tipv_mag;

    if (ratio >= CLOUD_HORIZ_RATIO)
    {
      g_gest_feat_cloud = g_imu.tipv_mag / CLOUD_TIPV_TH;
      if (g_gest_feat_cloud >= 1.0f)
      {
        g_gest_hit_cloud = 1;
        if (g_gest_feat_cloud > best)
        {
          best = g_gest_feat_cloud;
          cand = GEST_CLOUD;
          /* 方向：绕天顶方向的角速度符号。+1 / -1 互为反向（左扫/右扫）*/
          dir  = (dot3(g_imu.omega_par, g_imu.up) >= 0.0f) ? 1 : -1;
        }
      }
    }
  }

  /* 3) 撩：剑尖线速度以竖直向上为主 ------------------------------------- */
  g_gest_feat_lift = 0.0f;
  g_gest_hit_lift  = 0;
  if ((g_imu.tipv_mag > 1.0f) && (g_imu.tipv_vert > 0.0f))
  {
    float ratio = g_imu.tipv_vert / g_imu.tipv_mag;

    if (ratio >= LIFT_VERT_RATIO)
    {
      g_gest_feat_lift = g_imu.tipv_vert / LIFT_TIPV_TH;
      if (g_gest_feat_lift >= 1.0f)
      {
        g_gest_hit_lift = 1;
        if (g_gest_feat_lift > best)
        {
          best = g_gest_feat_lift;
          cand = GEST_LIFT;
          dir  = 1;               /* 撩固定向上；向下的留给 GEST_CHOP */
        }
      }
    }
  }

  /* 4) 候选去抖 + 冷却 --------------------------------------------------- */
  if (cand != s_cand)
  {
    s_cand     = cand;
    s_cand_cnt = 0;
  }

  if (cand == GEST_NONE)
  {
    return;
  }

  if (s_cand_cnt < 0xFFu)
  {
    s_cand_cnt++;
  }

  if (s_cand_cnt < GEST_CONFIRM_SAMPLES)
  {
    return;                       /* 还没连续达标，先不认 */
  }

  if ((uint32_t)(now_ms - s_last_fire[cand]) < GEST_COOLDOWN_MS)
  {
    return;                       /* 冷却中 */
  }

  /* 5) 出事件 ----------------------------------------------------------- */
  ev.id   = cand;
  ev.dir  = dir;
  ev.t_ms = now_ms;
  (void)app_event_push(&ev);

  s_last_fire[cand] = now_ms;
  s_cand_cnt        = 0;          /* 触发后重新计数，避免一次挥动连发 */

  g_gest_last_id = cand;
  g_gest_last_dir = dir;
  g_gest_fire_count++;
}
