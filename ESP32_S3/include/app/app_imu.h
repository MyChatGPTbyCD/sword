/**
  ******************************************************************************
  * @file    app_imu.h
  * @brief   姿态解算（纯数学，不出现任何 HAL 符号）
  *
  *          核心思想：拿加速度计静止时的读数（指向天，记作 up）当绝对参考系，
  *          把陀螺仪和加速度拆成三个互相正交的方向，后面动作识别只看这三份能量：
  *
  *            omega_par  = 绕竖直轴转     -> 水平面划弧   （云）
  *            omega_perp = 竖直面内翻腕   -> 剑尖上下划   （撩 / 劈）
  *            acc_dyn 沿剑身          -> 不转、纯前送 （刺）
  *
  *          好处：跟握剑角度无关，举起剑、斜着握都不影响判定。
  *
  *          剑身轴向 blade（柄 -> 尖）由 bsp_config.h 的 SWORD_AXIS_* 决定。
  *          符号约定（2026-12-15 理顺）：
  *            加速度计静止时输出向上（up）；tilt = -dot(blade, up)，
  *            剑尖朝下 +1，剑尖朝上 -1，水平 0。
  ******************************************************************************
  */

#ifndef __APP_IMU_H
#define __APP_IMU_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  /* ---------- 原始值（调试器观察用）---------- */
  int16_t acc_raw[3];
  int16_t gyro_raw[3];      /* 已扣掉上电标定的零偏 */

  /* ---------- 物理量 ---------- */
  float   acc_g[3];         /* 加速度，单位 g */
  float   gyro_dps[3];      /* 角速度，单位 度/秒 */

  /* ---------- 重力参考方向（加速度计低通，静止时指向天）---------- */
  float   acc_lpf[3];       /* 低通后的加速度，含大小，单位 g */
  float   up[3];            /* 单位化，指向天（真实向上） */

  /* ---------- 角速度分解 ---------- */
  float   omega_par[3];     /* 沿竖直轴（up）的分量 */
  float   omega_perp[3];    /* 垂直竖直轴的分量 */
  float   omega_par_mag;
  float   omega_perp_mag;
  float   omega_mag;

  /* ---------- 动态加速度（扣掉重力参考的"你使劲那一下"）---------- */
  float   acc_dyn[3];
  float   acc_dyn_along_blade; /* 沿剑身向尖的分量，+ 为向前送 */
  float   acc_dyn_mag;

  /* ---------- 剑身姿态 ---------- */
  float   blade[3];         /* 剑身轴向单位向量（柄 -> 尖） */
  float   tilt;             /* -dot(blade, up)：+1 剑尖笔直朝下，-1 朝上，0 水平 */

  /* ---------- 剑尖线速度（相对 IMU，除以剑长）---------- */
  float   tipv[3];          /* ∝ ω × blade，单位 dps */
  float   tipv_mag;
  float   tipv_vert;        /* 竖直分量，+ 向上 */
  float   tipv_horiz;       /* 水平分量幅值 */

  uint8_t valid;            /* 1 = 本轮数据有效 */
} app_imu_state_t;

/* 全局一处，调试器直接加 g_imu 即可看全部特征 */
extern app_imu_state_t g_imu;

void app_imu_init(void);

/* 读一次传感器并重算全部特征。调用频率 = IMU_SAMPLE_HZ */
void app_imu_update(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_IMU_H */
