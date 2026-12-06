/**
  ******************************************************************************
  * @file    bsp_mpu6050.c
  * @brief   MPU6050 驱动实现（ESP32-S3 / i2c_master 新驱动）
  *
  *          和 ARM 版（HAL_I2C_Mem_Read）的区别：
  *          ESP-IDF 的 i2c_master 有 i2c_master_transmit_receive()，
  *          一次调用就是「写寄存器地址 + 重复起始 + 读 N 字节」，
  *          正好是 MPU6050 要的时序，不用自己拼两次传输。
  *
  *          ⚠️ 加速度**不做**零偏消除。重力是 app 层唯一的绝对参考系（SWD-0016）。
  ******************************************************************************
  */

#include "bsp_mpu6050.h"
#include "bsp_config.h"
#include "bsp_time.h"

#include "driver/i2c_master.h"
#include "esp_log.h"

/* ---- 寄存器 ---- */
#define MPU_SMPLRT_DIV     0x19u
#define MPU_CONFIG         0x1Au
#define MPU_GYRO_CONFIG    0x1Bu
#define MPU_ACCEL_CONFIG   0x1Cu
#define MPU_ACCEL_XOUT_H   0x3Bu
#define MPU_PWR_MGMT_1     0x6Bu
#define MPU_WHO_AM_I       0x75u

#define MPU_I2C_TIMEOUT_MS 50

static const char *TAG = "mpu6050";

static i2c_master_bus_handle_t  s_bus = NULL;
static i2c_master_dev_handle_t  s_dev = NULL;

int16_t bsp_mpu6050_gyro_bias[3] = {0, 0, 0};
uint8_t bsp_mpu6050_whoami = 0;

/* -------------------------------------------------------------------------- */

static esp_err_t mpu_write_reg(uint8_t reg, uint8_t val)
{
  uint8_t buf[2];

  buf[0] = reg;
  buf[1] = val;
  return i2c_master_transmit(s_dev, buf, sizeof(buf), MPU_I2C_TIMEOUT_MS);
}

static esp_err_t mpu_read_regs(uint8_t reg, uint8_t *out, size_t len)
{
  return i2c_master_transmit_receive(s_dev, &reg, 1, out, len, MPU_I2C_TIMEOUT_MS);
}

/* -------------------------------------------------------------------------- */

uint8_t bsp_mpu6050_init(void)
{
  uint8_t  id = 0x00;
  uint8_t  rc = 0;

  /* 1. 建 I2C 主总线（只建一次；重复 init 直接复用）*/
  if (s_bus == NULL)
  {
    i2c_master_bus_config_t bus_cfg = {
      .i2c_port          = IMU_I2C_PORT,
      .sda_io_num        = IMU_I2C_SDA_GPIO,
      .scl_io_num        = IMU_I2C_SCL_GPIO,
      .clk_source        = I2C_CLK_SRC_DEFAULT,
      .glitch_ignore_cnt = 7,
      .flags.enable_internal_pullup = true,
    };

    if (i2c_new_master_bus(&bus_cfg, &s_bus) != ESP_OK)
    {
      ESP_LOGE(TAG, "i2c_new_master_bus failed (SDA=%d SCL=%d)",
               IMU_I2C_SDA_GPIO, IMU_I2C_SCL_GPIO);
      s_bus = NULL;
      return 1u;
    }
  }

  /* 2. 挂上从机 */
  if (s_dev == NULL)
  {
    i2c_device_config_t dev_cfg = {
      .dev_addr_length = I2C_ADDR_BIT_LEN_7,
      .device_address  = IMU_I2C_ADDR7,
      .scl_speed_hz    = IMU_I2C_HZ,
    };

    if (i2c_master_bus_add_device(s_bus, &dev_cfg, &s_dev) != ESP_OK)
    {
      ESP_LOGE(TAG, "add_device 0x%02X failed", IMU_I2C_ADDR7);
      s_dev = NULL;
      return 1u;
    }
  }

  /* 3. 探活。兼容片可能回 0x74 而不是 0x68，
   *    只要不是 0x00/0xFF 就算通了（SWD-0008）*/
  if (mpu_read_regs(MPU_WHO_AM_I, &id, 1) != ESP_OK)
  {
    bsp_mpu6050_whoami = 0x00;
    ESP_LOGE(TAG, "WHO_AM_I read failed -- check wiring / pull-ups");
    return 2u;
  }
  bsp_mpu6050_whoami = id;
  if ((id == 0x00u) || (id == 0xFFu))
  {
    ESP_LOGE(TAG, "WHO_AM_I = 0x%02X, chip not responding", id);
    return 2u;
  }
  ESP_LOGI(TAG, "WHO_AM_I = 0x%02X", id);

  /* 4. 复位 */
  if (mpu_write_reg(MPU_PWR_MGMT_1, 0x80u) != ESP_OK)
  {
    rc = 1u;
  }
  bsp_time_delay_ms(100);

  /* 5. 解除休眠，时钟源用 X 轴陀螺 PLL（比内部 RC 稳）*/
  if (mpu_write_reg(MPU_PWR_MGMT_1, 0x01u) != ESP_OK)
  {
    rc = 1u;
  }

  /* 6. 采样分频 = 0（内部 1kHz），我们是轮询读，不靠它 */
  if (mpu_write_reg(MPU_SMPLRT_DIV, 0x00u) != ESP_OK)
  {
    rc = 1u;
  }

  /* 7. DLPF = 2：加速度 94Hz / 陀螺 98Hz，正好配 200Hz 采样 */
  if (mpu_write_reg(MPU_CONFIG, 0x02u) != ESP_OK)
  {
    rc = 1u;
  }

  /* 8. 陀螺 ±2000dps -> FS_SEL = 3 */
  if (mpu_write_reg(MPU_GYRO_CONFIG, 0x18u) != ESP_OK)
  {
    rc = 1u;
  }

  /* 9. 加速度 ±8g -> AFS_SEL = 2（±2g 在挥剑时会削顶，峰值失真）*/
  if (mpu_write_reg(MPU_ACCEL_CONFIG, 0x10u) != ESP_OK)
  {
    rc = 1u;
  }

  bsp_time_delay_ms(50);

  if (rc != 0u)
  {
    ESP_LOGE(TAG, "config register write failed");
    return 3u;
  }
  return 0u;
}

/* -------------------------------------------------------------------------- */

uint8_t bsp_mpu6050_read(bsp_imu_raw_t *out)
{
  uint8_t buf[14];

  if ((out == NULL) || (s_dev == NULL))
  {
    return 1u;
  }

  /* 一次读全 14 字节：acc(6) + temp(2) + gyro(6)。
   * 千万别拆成两次读 —— 两次之间会漏时间，动作判定的相位就乱了。 */
  if (mpu_read_regs(MPU_ACCEL_XOUT_H, buf, sizeof(buf)) != ESP_OK)
  {
    return 1u;
  }

  out->acc[0] = (int16_t)(((uint16_t)buf[0] << 8) | buf[1]);
  out->acc[1] = (int16_t)(((uint16_t)buf[2] << 8) | buf[3]);
  out->acc[2] = (int16_t)(((uint16_t)buf[4] << 8) | buf[5]);
  /* buf[6..7] 是温度，跳过 */
  out->gyro[0] = (int16_t)(((uint16_t)buf[8]  << 8) | buf[9]);
  out->gyro[1] = (int16_t)(((uint16_t)buf[10] << 8) | buf[11]);
  out->gyro[2] = (int16_t)(((uint16_t)buf[12] << 8) | buf[13]);

  return 0u;
}

/* -------------------------------------------------------------------------- */

void bsp_mpu6050_calibrate(uint16_t ms)
{
  bsp_imu_raw_t raw;
  int32_t  sum[3] = {0, 0, 0};
  uint16_t n = 0;
  uint32_t start = bsp_time_ms();

  /* 必须静止。手别碰，剑放平或立住都行，只要不动。 */
  while ((uint32_t)(bsp_time_ms() - start) < (uint32_t)ms)
  {
    if (bsp_mpu6050_read(&raw) == 0u)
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

  ESP_LOGI(TAG, "calibrated %u samples, bias = %d / %d / %d",
           (unsigned)n,
           bsp_mpu6050_gyro_bias[0],
           bsp_mpu6050_gyro_bias[1],
           bsp_mpu6050_gyro_bias[2]);
}
