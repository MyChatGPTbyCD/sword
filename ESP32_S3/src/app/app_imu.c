/**
  ******************************************************************************
  * @file    app_imu.c
  * @brief   姿态解算实现
  *
  *  约定（2026-12-15 理顺）：
  *    加速度计静止时输出的是「向上」的比力（+1g 指天），
  *    低通后单位化记作 up（真实向上）。
  *    blade 是剑身单位向量，从剑柄指向剑尖。
  *    tilt = -dot(blade, up)：剑尖朝下 +1，剑尖朝上 -1，水平 0。
  *    tipv = ω × blade，是「剑尖相对 IMU 的线速度 ÷ 剑长」，单位 dps。
  ******************************************************************************
  */

#include "app_imu.h"
#include "bsp_config.h"
#include "bsp_mpu6050.h"

#include <math.h>

app_imu_state_t g_imu;

/* 加速度低通系数：1/2^SHIFT */
#define IMU_LPF_ALPHA   (1.0f / (float)(1u << IMU_GRAV_LPF_SHIFT))

static uint8_t s_acc_lpf_seeded = 0;

/* -------------------------------------------------------------------------- */

static float vec_dot(const float *a, const float *b)
{
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static float vec_norm(const float *a)
{
  return sqrtf(vec_dot(a, a));
}

/* -------------------------------------------------------------------------- */

void app_imu_init(void)
{
  uint8_t i;

  for (i = 0; i < 3; i++)
  {
    g_imu.acc_raw[i]     = 0;
    g_imu.gyro_raw[i]    = 0;
    g_imu.acc_g[i]       = 0.0f;
    g_imu.gyro_dps[i]    = 0.0f;
    g_imu.acc_lpf[i]     = 0.0f;
    g_imu.up[i]          = 0.0f;
    g_imu.omega_par[i]   = 0.0f;
    g_imu.omega_perp[i]  = 0.0f;
    g_imu.acc_dyn[i]     = 0.0f;
    g_imu.tipv[i]        = 0.0f;
  }

  /* 剑身轴向（柄 -> 尖）来自安装标定，这里归一化一次 */
  g_imu.blade[0] = SWORD_AXIS_X;
  g_imu.blade[1] = SWORD_AXIS_Y;
  g_imu.blade[2] = SWORD_AXIS_Z;
  {
    float n = vec_norm(g_imu.blade);
    if (n < 1e-6f)
    {
      g_imu.blade[0] = 0.0f;
      g_imu.blade[1] = 1.0f;
      g_imu.blade[2] = 0.0f;
      n = 1.0f;
    }
    g_imu.blade[0] /= n;
    g_imu.blade[1] /= n;
    g_imu.blade[2] /= n;
  }

  g_imu.omega_par_mag      = 0.0f;
  g_imu.omega_perp_mag     = 0.0f;
  g_imu.omega_mag          = 0.0f;
  g_imu.acc_dyn_along_blade = 0.0f;
  g_imu.acc_dyn_mag        = 0.0f;
  g_imu.tilt               = 0.0f;
  g_imu.tipv_mag           = 0.0f;
  g_imu.tipv_vert          = 0.0f;
  g_imu.tipv_horiz         = 0.0f;
  g_imu.valid              = 0;
  s_acc_lpf_seeded         = 0;
}

/* -------------------------------------------------------------------------- */

void app_imu_update(void)
{
  bsp_imu_raw_t raw;
  float amag;
  float par;
  uint8_t i;

  if (bsp_mpu6050_read(&raw) != 0u)
  {
    g_imu.valid = 0;
    return;
  }

  /* 1) 原始 -> 物理量。陀螺**只扣上电标定的零偏**；
   *    加速度一个零偏都不扣 —— 加速度计静止时的方向就是参考系本身。 */
  for (i = 0; i < 3; i++)
  {
    int16_t g_lsb = (int16_t)(raw.gyro[i] - bsp_mpu6050_gyro_bias[i]);

    g_imu.acc_raw[i]  = raw.acc[i];
    g_imu.gyro_raw[i] = g_lsb;

    g_imu.acc_g[i]    = (float)raw.acc[i] / IMU_ACC_LSB_PER_G;
    g_imu.gyro_dps[i] = (float)g_lsb / IMU_GYRO_LSB_PER_DPS;
  }

  /* 2) 加速度低通：抓"剑现在指向哪"，滤掉挥剑那一刻的瞬态 */
  if (!s_acc_lpf_seeded)
  {
    for (i = 0; i < 3; i++)
    {
      g_imu.acc_lpf[i] = g_imu.acc_g[i];
    }
    s_acc_lpf_seeded = 1;
  }
  else
  {
    for (i = 0; i < 3; i++)
    {
      g_imu.acc_lpf[i] += (g_imu.acc_g[i] - g_imu.acc_lpf[i]) * IMU_LPF_ALPHA;
    }
  }

  amag = vec_norm(g_imu.acc_lpf);
  if (amag < 0.20f)
  {
    /* 接近失重 / 数据异常，保留上一次姿态基准，本轮不作数 */
    g_imu.valid = 0;
    return;
  }

  for (i = 0; i < 3; i++)
  {
    g_imu.up[i] = g_imu.acc_lpf[i] / amag;   /* 真实向上 */
  }

  /* 3) 角速度分解：绕竖直轴 / 垂直竖直轴 */
  par = vec_dot(g_imu.gyro_dps, g_imu.up);

  for (i = 0; i < 3; i++)
  {
    g_imu.omega_par[i]  = par * g_imu.up[i];
    g_imu.omega_perp[i] = g_imu.gyro_dps[i] - g_imu.omega_par[i];
  }
  g_imu.omega_par_mag  = fabsf(par);
  g_imu.omega_perp_mag = vec_norm(g_imu.omega_perp);
  g_imu.omega_mag      = vec_norm(g_imu.gyro_dps);

  /* 4) 动态加速度 = 当前 - 加速度低通（重力参考） */
  for (i = 0; i < 3; i++)
  {
    g_imu.acc_dyn[i] = g_imu.acc_g[i] - g_imu.acc_lpf[i];
  }
  g_imu.acc_dyn_along_blade = vec_dot(g_imu.acc_dyn, g_imu.blade);
  g_imu.acc_dyn_mag         = vec_norm(g_imu.acc_dyn);

  /* 5) 剑身姿态 + 剑尖线速度方向 */
  g_imu.tilt = -vec_dot(g_imu.blade, g_imu.up);

  /* tipv = ω × blade = (剑尖相对 IMU 的线速度) / 剑长，不需要积分 */
  g_imu.tipv[0] = g_imu.gyro_dps[1] * g_imu.blade[2] - g_imu.gyro_dps[2] * g_imu.blade[1];
  g_imu.tipv[1] = g_imu.gyro_dps[2] * g_imu.blade[0] - g_imu.gyro_dps[0] * g_imu.blade[2];
  g_imu.tipv[2] = g_imu.gyro_dps[0] * g_imu.blade[1] - g_imu.gyro_dps[1] * g_imu.blade[0];

  g_imu.tipv_mag  = vec_norm(g_imu.tipv);
  g_imu.tipv_vert = vec_dot(g_imu.tipv, g_imu.up);   /* 投影到"向上" */

  {
    float h2 = g_imu.tipv_mag * g_imu.tipv_mag - g_imu.tipv_vert * g_imu.tipv_vert;
    g_imu.tipv_horiz = (h2 > 0.0f) ? sqrtf(h2) : 0.0f;
  }

  g_imu.valid = 1;
}
