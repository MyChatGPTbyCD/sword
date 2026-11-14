/**
  ******************************************************************************
  * @file    app_imu.h
  * @brief   姿态解算（纯数学，不出现任何 HAL 符号）
  *
  *          核心思想：**拿重力当绝对参考系**，把陀螺仪和加速度拆成
  *          三个互相正交的方向，后面动作识别只看这三份能量：
  *
  *            ω_par  = 绕竖直轴转     -> 水平面划弧   （云）
  *            ω_perp = 竖直面内翻腕   -> 剑尖上下划   （撩 / 劈）
  *            acc_dyn 沿剑身          -> 不转、纯前送 （刺）
  *
  *          好处：跟握剑角度无关，举起剑、斜着握都不影响判定。
  *
  *          剑身轴向 L̂ 由 bsp_config.h 的 SWORD_AXIS_* 决定。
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
  /* ---------- 原始值（Keil Watch 观察用）---------- */
  int16_t acc_raw[3];
  int16_t gyro_raw[3];      /* 已扣掉上电标定的零偏 */

  /* ---------- 物理量 ---------- */
  float   acc_g[3];         /* 加速度，单位 g */
  float   gyro_dps[3];      /* 角速度，单位 度/秒 */

  /* ---------- 重力基准（低通，永远指向地）---------- */
  float   grav[3];          /* 含大小，单位 g */
  float   ghat[3];          /* 单位化，指向地 */
  float   up[3];            /* 天顶方向 = -ghat */

  /* ---------- 角速度分解 ---------- */
  float   omega_par[3];     /* 绕竖直轴分量 */
  float   omega_perp[3];    /* 垂直竖直轴分量 */
  float   omega_par_mag;
  float   omega_perp_mag;
  float   omega_mag;

  /* ---------- 动态加速度（扣掉重力的"你使劲那一下"）---------- */
  float   acc_dyn[3];
  float   acc_dyn_along_L;  /* 沿剑身向尖的分量，+ 为向前送 */
  float   acc_dyn_mag;

  /* ---------- 剑身姿态 ---------- */
  float   Lhat[3];          /* 剑身轴向单位向量（柄->尖）*/
  float   tilt;             /* L̂·ĝ：+1 剑尖笔直朝下，-1 朝上，0 水平 */

  /* ---------- 剑尖线速度方向（∝ ω × L̂）---------- */
  float   tipv[3];
  float   tipv_mag;
  float   tipv_vert;        /* 竖直分量，+ 向上 */
  float   tipv_horiz;       /* 水平分量幅值 */

  uint8_t valid;            /* 1 = 本轮数据有效 */
} app_imu_state_t;

/* 全局一处，Keil Watch 直接加 g_imu 即可看全部特征 */
extern app_imu_state_t g_imu;

void app_imu_init(void);

/* 读一次传感器并重算全部特征。调用频率 = IMU_SAMPLE_HZ */
void app_imu_update(void);

#ifdef __cplusplus
}
#endif

#endif /* __APP_IMU_H */
