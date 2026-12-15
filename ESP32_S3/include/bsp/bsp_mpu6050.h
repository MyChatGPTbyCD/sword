/**
  ******************************************************************************
  * @file    bsp_mpu6050.h
  * @brief   MPU6050 裸驱动（ESP32-S3 / i2c_master 新驱动）
  *
  *          只负责「把 14 字节原始数据搬出来」和「标定陀螺零偏」。
  *          姿态解算、动作识别一律在 app 层，BSP 不出算法。
  *
  *          注意：加速度**不做**任何零偏消除 —— 加速度计静止时的方向是 app 层
  *          唯一的绝对参考系（静止时指向天），扣掉就什么都算不出来了（SWD-0016）。
  *
  * ---- 零偏标定的设计（2026-12-06 修订）----
  *   每次上电现场标定，但**必须先确认板子是静止的**：
  *     采样 → 算每轴标准差 → 超过 IMU_CALIB_MAX_STD_DPS 就判定在动 → 重试
  *     全部重试失败 → 从 NVS 读上次成功的值兜底
  *     连 NVS 都没有 → 用 0（等于不扣零偏，宁可不准也不要一个错误的偏移）
  *
  *   存 NVS 的作用是**兜底**，不是主用值 —— 原因见 bsp_config.h 里的说明。
  ******************************************************************************
  */

#ifndef __BSP_MPU6050_H
#define __BSP_MPU6050_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct
{
  int16_t acc[3];    /* ax, ay, az  原始 LSB（±8g  -> 4096 LSB/g）*/
  int16_t gyro[3];   /* gx, gy, gz  原始 LSB（±2000dps -> 16.4 LSB/dps，未扣零偏）*/
  int16_t temp_raw;  /* 芯片温度原始值，换算：C = raw / 340.0 + 36.53 */
} bsp_imu_raw_t;

/* 标定结果码 */
#define BSP_MPU_CALIB_FRESH    0u   /* 本次现场标定成功（最理想）*/
#define BSP_MPU_CALIB_STORED   1u   /* 现场没测成，用 NVS 里的旧值兜底 */
#define BSP_MPU_CALIB_NONE     2u   /* 既没测成也没旧值，零偏置 0 */

/* 返回值：0 = 成功，1 = I2C 总线建不起来，2 = 探活失败（WHO_AM_I 是 0x00/0xFF），
 *         3 = 配置寄存器写失败 */
uint8_t bsp_mpu6050_init(void);

/* 一次突发读 14 字节（0x3B~0x48），返回值 0 = 成功 */
uint8_t bsp_mpu6050_read(bsp_imu_raw_t *out);

/* 静止标定陀螺零偏。
 * 返回 BSP_MPU_CALIB_* —— 调用方据此决定要不要提示用户。
 * 内部会做「动没动」检测并自动重试，最多 IMU_CALIB_RETRY 轮。 */
uint8_t bsp_mpu6050_calibrate(uint16_t ms);

/* 把当前零偏写进 NVS（标定成功时自动调，也可以手动调）*/
uint8_t bsp_mpu6050_bias_save(void);

/* 从 NVS 读零偏到 bsp_mpu6050_gyro_bias[]，返回 0 = 读到 */
uint8_t bsp_mpu6050_bias_load(void);

/* 清掉 NVS 里的零偏（换装配、发现标定一直不对时用）*/
uint8_t bsp_mpu6050_bias_erase(void);

/* ---------------- 剑身轴向 blade 的自动标定 ---------------- */
/* 把剑竖直（剑尖朝下）保持静止：窗口内平均加速度朝上，取反得到 blade（柄 -> 尖）。
 * 测出来的值无量纲、单位化，存在 NVS 里，每次上电自动加载。 */

/* 把 bsp_sword_axis[] 写进 NVS */
uint8_t bsp_mpu6050_axis_save(void);

/* 从 NVS 读轴向到 bsp_sword_axis[]，返回 0 = 读到 */
uint8_t bsp_mpu6050_axis_load(void);

/* 清掉 NVS 里的轴向，回到编译期常数 */
uint8_t bsp_mpu6050_axis_erase(void);

/* 这台机器是否已经出厂标定过（NVS 里零偏 + 轴向都有效）。
 * 返回 1 时，开机流程可以直接跳过标定 —— 玩家零操作。
 * 内部会真正读一遍并校验 magic，不是只看键存不存在。 */
uint8_t bsp_mpu6050_calibration_complete(void);

/* ---------------- 全局，调试器 / 日志直接看 ---------------- */
extern int16_t  bsp_mpu6050_gyro_bias[3];
extern uint8_t  bsp_mpu6050_whoami;

extern uint8_t  g_mpu_calib_result;      /* BSP_MPU_CALIB_* */
extern float    g_mpu_calib_noise_dps;   /* 最后一次采样窗口的陀螺标准差（dps）*/
extern float    g_mpu_calib_acc_g;       /* 最后一次采样窗口的加速度标准差（g）*/
extern uint16_t g_mpu_calib_samples;     /* 最后一次窗口采了多少样本 */
extern int16_t  g_mpu_calib_temp_c;      /* 标定时的芯片温度（°C）*/
extern uint8_t  g_mpu_calib_attempts;    /* 实际用了几轮才成 */

/* 实测得到的剑身轴向 blade（单位向量，柄 -> 尖）。valid = 1 时才有效 */
extern float    bsp_sword_axis[3];
extern uint8_t  bsp_sword_axis_valid;

/* 运行时零偏自动跟踪刷新了多少次（两次刷新之间至少静止 2 秒）*/
extern uint16_t g_bias_autozero_updates;

#ifdef __cplusplus
}
#endif

#endif /* __BSP_MPU6050_H */
