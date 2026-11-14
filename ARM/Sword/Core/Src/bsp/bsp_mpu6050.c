/**
  ******************************************************************************
  * @file    bsp_mpu6050.c
  * @brief   MPU6050 裸驱动实现
  ******************************************************************************
  */

#include "bsp_mpu6050.h"
#include "bsp_config.h"
#include "bsp_time.h"
#include "i2c.h"

/* 寄存器 */
#define MPU_SMPLRT_DIV     0x19u
#define MPU_CONFIG         0x1Au
#define MPU_GYRO_CONFIG    0x1Bu
#define MPU_ACCEL_CONFIG   0x1Cu
#define MPU_ACCEL_XOUT_H   0x3Bu
#define MPU_PWR_MGMT_1     0x6Bu
#define MPU_WHO_AM_I       0x75u

#define MPU_ADDR_W         ((uint16_t)(IMU_I2C_ADDR7 << 1))
#define MPU_I2C_TIMEOUT    50u

int16_t bsp_mpu6050_gyro_bias[3] = {0, 0, 0};
uint8_t bsp_mpu6050_whoami = 0;

/* -------------------------------------------------------------------------- */

static uint8_t mpu_write_reg(uint8_t reg, uint8_t val)
{
  if (HAL_I2C_Mem_Write(&hi2c1, MPU_ADDR_W, reg, I2C_MEMADD_SIZE_8BIT,
                        &val, 1, MPU_I2C_TIMEOUT) != HAL_OK)
  {
    return 1;
  }
  return 0;
}

/* -------------------------------------------------------------------------- */

uint8_t bsp_mpu6050_init(void)
{
  uint8_t id = 0;
  uint8_t rc = 0;

  /* 1. 探活。兼容片可能回 0x74 而不是 0x68，只要不是 0x00/0xFF 就算通了（SWD-0008）*/
  if (HAL_I2C_Mem_Read(&hi2c1, MPU_ADDR_W, MPU_WHO_AM_I, I2C_MEMADD_SIZE_8BIT,
                       &id, 1, MPU_I2C_TIMEOUT) != HAL_OK)
  {
    bsp_mpu6050_whoami = 0x00;
    return 1;
  }
  bsp_mpu6050_whoami = id;
  if ((id == 0x00u) || (id == 0xFFu))
  {
    return 1;
  }

  /* 2. 复位 */
  rc |= mpu_write_reg(MPU_PWR_MGMT_1, 0x80u);
  bsp_time_delay_ms(100);

  /* 3. 解除休眠，时钟源用 X 轴陀螺 PLL（比内部 RC 稳）*/
  rc |= mpu_write_reg(MPU_PWR_MGMT_1, 0x01u);

  /* 4. 采样分频 = 0（内部 1kHz），我们是轮询读，不靠它 */
  rc |= mpu_write_reg(MPU_SMPLRT_DIV, 0x00u);

  /* 5. DLPF = 2：加速度 94Hz / 陀螺 98Hz，正好配 200Hz 采样 */
  rc |= mpu_write_reg(MPU_CONFIG, 0x02u);

  /* 6. 陀螺 ±2000dps -> FS_SEL = 3 */
  rc |= mpu_write_reg(MPU_GYRO_CONFIG, 0x18u);

  /* 7. 加速度 ±8g -> AFS_SEL = 2（±2g 在挥剑时会削顶，峰值失真）*/
  rc |= mpu_write_reg(MPU_ACCEL_CONFIG, 0x10u);

  bsp_time_delay_ms(50);

  return (rc != 0u) ? 2u : 0u;
}

uint8_t bsp_mpu6050_read(bsp_imu_raw_t *out)
{
  uint8_t buf[14];

  if (out == 0)
  {
    return 1;
  }

  /* 一次读全 14 字节：acc(6) + temp(2) + gyro(6)。
   * 千万别拆成两次读 —— 两次之间会漏时间，动作判定的相位就乱了。 */
  if (HAL_I2C_Mem_Read(&hi2c1, MPU_ADDR_W, MPU_ACCEL_XOUT_H, I2C_MEMADD_SIZE_8BIT,
                       buf, 14, MPU_I2C_TIMEOUT) != HAL_OK)
  {
    return 1;
  }

  out->acc[0] = (int16_t)(((uint16_t)buf[0] << 8) | buf[1]);
  out->acc[1] = (int16_t)(((uint16_t)buf[2] << 8) | buf[3]);
  out->acc[2] = (int16_t)(((uint16_t)buf[4] << 8) | buf[5]);
  /* buf[6..7] 是温度，跳过 */
  out->gyro[0] = (int16_t)(((uint16_t)buf[8]  << 8) | buf[9]);
  out->gyro[1] = (int16_t)(((uint16_t)buf[10] << 8) | buf[11]);
  out->gyro[2] = (int16_t)(((uint16_t)buf[12] << 8) | buf[13]);

  return 0;
}

void bsp_mpu6050_calibrate(uint16_t ms)
{
  bsp_imu_raw_t raw;
  int32_t sum[3] = {0, 0, 0};
  uint16_t n = 0;
  uint32_t start = bsp_time_ms();

  /* 必须静止。手别碰，剑放平或立住都行，只要不动。 */
  while ((uint32_t)(bsp_time_ms() - start) < ms)
  {
    if (bsp_mpu6050_read(&raw) == 0)
    {
      sum[0] += raw.gyro[0];
      sum[1] += raw.gyro[1];
      sum[2] += raw.gyro[2];
      n++;
    }
    bsp_time_delay_ms(IMU_PERIOD_MS);
  }

  if (n > 0u)
  {
    bsp_mpu6050_gyro_bias[0] = (int16_t)(sum[0] / (int32_t)n);
    bsp_mpu6050_gyro_bias[1] = (int16_t)(sum[1] / (int32_t)n);
    bsp_mpu6050_gyro_bias[2] = (int16_t)(sum[2] / (int32_t)n);
  }
}
