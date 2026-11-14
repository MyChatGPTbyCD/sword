/**
  ******************************************************************************
  * @file    bsp_mpu6050.h
  * @brief   MPU6050 裸驱动（I2C1 / PB6 SCL / PB7 SDA）
  *
  *          只负责「把 14 字节原始数据搬出来」和「标定陀螺零偏」。
  *          姿态解算、动作识别一律在 app 层，BSP 不出算法。
  *
  *          注意：加速度**不做**任何零偏消除 —— 重力是 app 层唯一的绝对参考系，
  *          扣掉就什么都算不出来了（老代码在这里踩过）。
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
} bsp_imu_raw_t;

/* 返回值：0 = 成功，1 = 通信失败（WHO_AM_I 读到 0x00/0xFF），2 = 配置写入失败 */
uint8_t bsp_mpu6050_init(void);

/* 一次突发读 14 字节（0x3B~0x48），返回值 0 = 成功 */
uint8_t bsp_mpu6050_read(bsp_imu_raw_t *out);

/* 静止标定陀螺零偏，ms 建议 1000。必须在设备完全静止时调用 */
void bsp_mpu6050_calibrate(uint16_t ms);

/* 全局，方便 Keil Watch 直接看 */
extern int16_t bsp_mpu6050_gyro_bias[3];
extern uint8_t bsp_mpu6050_whoami;

#ifdef __cplusplus
}
#endif

#endif /* __BSP_MPU6050_H */
