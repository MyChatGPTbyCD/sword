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
  *          ⚠️ 加速度**不做**零偏消除。加速度计静止时的方向是 app 层唯一的
  *          绝对参考系（SWD-0016）；静止时它指向**天**，不是指向地。
  *
  *  ---- 零偏标定为什么是「每次上电测」而不是「存 Flash 用一辈子」----
  *          MEMS 陀螺零偏不是常数：出厂初始值单个器件可差到 ±20 dps，
  *          温度每变 1°C 再漂，每次上电零位也会变。
  *          存下来的旧值换个温度用，大概率比现场测的更差。
  *
  *          真正的风险不是"每次测"，是"测的时候板子在动"。
  *          所以这里做了：标准差检测 → 重试 → NVS 兜底 → 全失败的降级。
  ******************************************************************************
  */

#include "bsp_mpu6050.h"
#include "bsp_config.h"
#include "bsp_time.h"

#include "driver/i2c_master.h"
#include "bsp_storage.h"
#include "esp_log.h"

#include <math.h>

/* ---- 寄存器 ---- */
#define MPU_SMPLRT_DIV     0x19u
#define MPU_CONFIG         0x1Au
#define MPU_GYRO_CONFIG    0x1Bu
#define MPU_ACCEL_CONFIG   0x1Cu
#define MPU_ACCEL_XOUT_H   0x3Bu
#define MPU_PWR_MGMT_1     0x6Bu
#define MPU_WHO_AM_I       0x75u

#define MPU_I2C_TIMEOUT_MS 50

/* 温度换算：C = raw / 340.0 + 36.53 */
#define MPU_TEMP_LSB_PER_DEG    340.0f
#define MPU_TEMP_OFFSET_C       36.53f

/* ---- 存储用的键名与版本号（实际读写都走 bsp_storage）---- */
#define NVS_KEY_BIAS            "gyrobias"     /* NVS key 最长 15 字符 */
#define NVS_KEY_AXIS            "swordaxis"
#define GYRO_BIAS_MAGIC         0x47594232u    /* 'GYB2'，改结构体时换一个数 */
#define SWORD_AXIS_MAGIC        0x53574132u    /* 'SWA2'：方向约定改为 blade（柄->尖），旧 SWA1 记录失效 */

/* 零偏记录。magic 和长度由 bsp_storage 加在数据头上，这里不放。 */
typedef struct
{
  int16_t  bias[3];        /* LSB */
  int16_t  temp_c;         /* 记录这条零偏时的芯片温度 */
  uint16_t sample_count;
  uint16_t reserved;
  uint32_t boot_count;     /* 标定于第几次上电 —— 用来判断这数据有多旧 */
} gyro_bias_rec_t;

/* 剑身轴向记录：blade 单位向量，柄 -> 尖 */
typedef struct
{
  float    axis[3];        /* 单位向量，柄->尖 */
  uint32_t reserved;
} sword_axis_rec_t;

static const char *TAG = "mpu6050";

static i2c_master_bus_handle_t  s_bus = NULL;
static i2c_master_dev_handle_t  s_dev = NULL;

int16_t bsp_mpu6050_gyro_bias[3] = {0, 0, 0};
uint8_t bsp_mpu6050_whoami = 0;

uint8_t  g_mpu_calib_result    = BSP_MPU_CALIB_NONE;
float    g_mpu_calib_noise_dps = 0.0f;
float    g_mpu_calib_acc_g     = 0.0f;
uint16_t g_mpu_calib_samples   = 0;
int16_t  g_mpu_calib_temp_c    = 0;
uint8_t  g_mpu_calib_attempts  = 0;

/* 剑身单位向量（柄 -> 尖）；由编译期常数初始化，可由 NVS/标定覆盖 */
float   bsp_sword_axis[3]      = {SWORD_AXIS_X, SWORD_AXIS_Y, SWORD_AXIS_Z};
uint8_t bsp_sword_axis_valid   = 0;

/* ---- 运行时零偏自动跟踪的内部状态（商品模式，玩家无感）---- */
#if (IMU_BIAS_AUTOZERO_ENABLE)
static int32_t  s_az_sum[3]  = {0, 0, 0};
static uint16_t s_az_count   = 0;
#endif
uint16_t g_bias_autozero_updates = 0;   /* 跟踪刷新次数，调试用 */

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

/* -------------------------------------------------------------------------- */
/*  存取：全部交给 bsp_storage，这里只管业务数据本身。
 *
 *  结构体里不再放 magic —— bsp_storage_kv_*_versioned 已经在数据头上
 *  加了 magic + 长度。以后改结构体，把这里传的 magic 换个数字，
 *  旧数据就自动失效，不用手动擦 Flash。
 * -------------------------------------------------------------------------- */

uint8_t bsp_mpu6050_bias_save(void)
{
  gyro_bias_rec_t rec;

  rec.bias[0]      = bsp_mpu6050_gyro_bias[0];
  rec.bias[1]      = bsp_mpu6050_gyro_bias[1];
  rec.bias[2]      = bsp_mpu6050_gyro_bias[2];
  rec.temp_c       = g_mpu_calib_temp_c;
  rec.sample_count = g_mpu_calib_samples;
  rec.reserved     = 0;
  rec.boot_count   = bsp_storage_boot_count();

  return (bsp_storage_kv_set_versioned(NVS_KEY_BIAS, GYRO_BIAS_MAGIC,
                                       &rec, sizeof(rec)) == BSP_STORAGE_OK)
         ? 0u : 1u;
}

uint8_t bsp_mpu6050_bias_load(void)
{
  gyro_bias_rec_t rec;

  if (bsp_storage_kv_get_versioned(NVS_KEY_BIAS, GYRO_BIAS_MAGIC,
                                   &rec, sizeof(rec)) != BSP_STORAGE_OK)
  {
    return 1u;                    /* 没存过 / 旧版本 / 读失败 */
  }

  bsp_mpu6050_gyro_bias[0] = rec.bias[0];
  bsp_mpu6050_gyro_bias[1] = rec.bias[1];
  bsp_mpu6050_gyro_bias[2] = rec.bias[2];

  /* 报一下这条记录有多旧 —— 存下来的值可信不可信，看启动次数 */
  {
    uint32_t cur = bsp_storage_boot_count();
    uint32_t age = (cur >= rec.boot_count) ? (cur - rec.boot_count) : 0u;

    ESP_LOGI(TAG, "bias loaded from NVS: %d / %d / %d  "
                  "(recorded at boot #%u, now #%u, %u boot(s) ago, %.1f C)",
             (int)rec.bias[0], (int)rec.bias[1], (int)rec.bias[2],
             (unsigned)rec.boot_count, (unsigned)cur, (unsigned)age,
             (double)rec.temp_c);
  }
  return 0u;
}

uint8_t bsp_mpu6050_bias_erase(void)
{
  return (bsp_storage_kv_erase(NVS_KEY_BIAS) == BSP_STORAGE_OK) ? 0u : 1u;
}

/* -------------------------------------------------------------------------- */

uint8_t bsp_mpu6050_axis_save(void)
{
  sword_axis_rec_t rec;

  rec.axis[0]  = bsp_sword_axis[0];
  rec.axis[1]  = bsp_sword_axis[1];
  rec.axis[2]  = bsp_sword_axis[2];
  rec.reserved = 0;

  return (bsp_storage_kv_set_versioned(NVS_KEY_AXIS, SWORD_AXIS_MAGIC,
                                       &rec, sizeof(rec)) == BSP_STORAGE_OK)
         ? 0u : 1u;
}

uint8_t bsp_mpu6050_axis_load(void)
{
  sword_axis_rec_t rec;
  float n;

  if (bsp_storage_kv_get_versioned(NVS_KEY_AXIS, SWORD_AXIS_MAGIC,
                                   &rec, sizeof(rec)) != BSP_STORAGE_OK)
  {
    return 1u;
  }

  /* 存进去时已经归一化过，这里再兜一次，防止 Flash 数据被写坏 */
  n = sqrtf(rec.axis[0] * rec.axis[0] + rec.axis[1] * rec.axis[1] +
            rec.axis[2] * rec.axis[2]);
  if (n < 0.5f)
  {
    return 1u;
  }

  bsp_sword_axis[0]    = rec.axis[0] / n;
  bsp_sword_axis[1]    = rec.axis[1] / n;
  bsp_sword_axis[2]    = rec.axis[2] / n;
  bsp_sword_axis_valid = 1u;
  return 0u;
}

uint8_t bsp_mpu6050_axis_erase(void)
{
  if (bsp_storage_kv_erase(NVS_KEY_AXIS) != BSP_STORAGE_OK)
  {
    return 1u;
  }

  bsp_sword_axis[0]    = SWORD_AXIS_X;
  bsp_sword_axis[1]    = SWORD_AXIS_Y;
  bsp_sword_axis[2]    = SWORD_AXIS_Z;
  bsp_sword_axis_valid = 0u;
  return 0u;
}

/* -------------------------------------------------------------------------- */

uint8_t bsp_mpu6050_calibration_complete(void)
{
  gyro_bias_rec_t  b;
  sword_axis_rec_t a;

  /* 真去读一遍并校验 magic，而不是只看键存在 ——
   * 结构体改版后旧记录还在，exists() 会返回 1 但内容是废的。 */
  if (bsp_storage_kv_get_versioned(NVS_KEY_BIAS, GYRO_BIAS_MAGIC,
                                   &b, sizeof(b)) != BSP_STORAGE_OK)
  {
    return 0u;
  }
  if (bsp_storage_kv_get_versioned(NVS_KEY_AXIS, SWORD_AXIS_MAGIC,
                                   &a, sizeof(a)) != BSP_STORAGE_OK)
  {
    return 0u;
  }
  return 1u;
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

  /* 试试从 NVS 读上次标定的剑身轴向（和传感器无关，但放这里最自然）*/
  if (bsp_mpu6050_axis_load() == 0u)
  {
    ESP_LOGI(TAG, "sword axis loaded from NVS: (%.3f, %.3f, %.3f)",
             bsp_sword_axis[0], bsp_sword_axis[1], bsp_sword_axis[2]);
  }

  return 0u;
}

/* -------------------------------------------------------------------------- */

/* 运行时零偏自动跟踪：每读一次数据就看一眼"现在是不是静止"。
 *
 * 判据是**瞬时偏离**而不是方差 —— 这是它比开机标定更可靠的原因：
 *   匀速转动时读数不等于 0，偏离必然超过阈值 -> 判定在动，不会污染零偏。
 *   （开机标定用方差，匀速转动时方差很小，抓不到，这是已知盲区。）
 *
 * 连续静止 IMU_BIAS_AUTOZERO_SAMPLES 拍后，用这段的均值整段替换零偏。
 * 400 拍 = 2 秒，均值噪声已经很小，直接替换比慢速 IIR 收敛快、无累积误差。 */
#if (IMU_BIAS_AUTOZERO_ENABLE)
static void bias_autozero_step(const int16_t gyro[3])
{
  int32_t dev_max = 0;
  int32_t limit;
  uint8_t i;

  limit = (int32_t)(IMU_BIAS_AUTOZERO_STILL_DPS * IMU_GYRO_LSB_PER_DPS);

  for (i = 0; i < 3u; i++)
  {
    int32_t d = (int32_t)gyro[i] - (int32_t)bsp_mpu6050_gyro_bias[i];

    if (d < 0)
    {
      d = -d;
    }
    if (d > dev_max)
    {
      dev_max = d;
    }
  }

  if (dev_max > limit)
  {
    /* 在动：清空重来。宁可少更新，也不要拿运动数据去污染零偏 */
    s_az_count = 0;
    s_az_sum[0] = 0;
    s_az_sum[1] = 0;
    s_az_sum[2] = 0;
    return;
  }

  for (i = 0; i < 3u; i++)
  {
    s_az_sum[i] += (int32_t)gyro[i];
  }
  s_az_count++;

  if (s_az_count >= (uint16_t)IMU_BIAS_AUTOZERO_SAMPLES)
  {
    uint8_t changed = 0;

    for (i = 0; i < 3u; i++)
    {
      int32_t nb = s_az_sum[i] / (int32_t)s_az_count;

      if (nb != (int32_t)bsp_mpu6050_gyro_bias[i])
      {
        bsp_mpu6050_gyro_bias[i] = (int16_t)nb;
        changed = 1u;
      }
    }

    if (changed != 0u)
    {
      g_bias_autozero_updates++;
      ESP_LOGI(TAG, "bias auto-refreshed while idle: %d / %d / %d (update #%u)",
               (int)bsp_mpu6050_gyro_bias[0],
               (int)bsp_mpu6050_gyro_bias[1],
               (int)bsp_mpu6050_gyro_bias[2],
               (unsigned)g_bias_autozero_updates);
    }

    s_az_count = 0;
    s_az_sum[0] = 0;
    s_az_sum[1] = 0;
    s_az_sum[2] = 0;
  }
}
#endif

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
  out->temp_raw = (int16_t)(((uint16_t)buf[6] << 8) | buf[7]);
  out->gyro[0] = (int16_t)(((uint16_t)buf[8]  << 8) | buf[9]);
  out->gyro[1] = (int16_t)(((uint16_t)buf[10] << 8) | buf[11]);
  out->gyro[2] = (int16_t)(((uint16_t)buf[12] << 8) | buf[13]);

#if (IMU_BIAS_AUTOZERO_ENABLE)
  /* 顺手做一次"静止检测 + 零偏跟踪"。玩家完全无感。 */
  bias_autozero_step(out->gyro);
#endif

  return 0u;
}

/* -------------------------------------------------------------------------- */

/* 采一个窗口，算零偏和「动没动」。
 *
 * 三路判据，层层把关：
 *   陀螺标准差  抓「抖动」       —— 手抖、走路、挥动
 *   加速度标准差 抓「转动」       —— 含匀速转动（重力方向会变）
 *   零偏幅值    抓「离谱值」     —— 绕竖直轴匀速转动的兜底（见下）
 *
 * 方差用 double 算：sumsq/n - mean² 这种写法在均值很大时精度会掉，
 * 虽然这个量级下 float32 实测也够用，但每次上电只算一次，double 无所谓。
 *
 * 返回 0 = 通过，1 = 样本太少，2 = 陀螺在抖，3 = 加速度在变，4 = 零偏离谱 */
static uint8_t measure_window(uint16_t ms, int16_t bias[3], float *noise_dps,
                              float *acc_g, uint16_t *samples, float *temp_c,
                              float acc_dir[3])
{
  bsp_imu_raw_t raw;
  int64_t  sum_g[3]  = {0, 0, 0};
  int64_t  sumsq_g[3] = {0, 0, 0};
  int64_t  sum_a[3]  = {0, 0, 0};
  int64_t  sumsq_a[3] = {0, 0, 0};
  int32_t  sum_temp  = 0;
  uint16_t n = 0;
  uint32_t start;
  uint8_t  i;
  double   worst_gyro_sd = 0.0;
  double   worst_acc_sd  = 0.0;

  start = bsp_time_ms();

  /* 顺手丢掉第一笔：刚唤醒/刚配置完，第一笔有时是旧数据 */
  (void)bsp_mpu6050_read(&raw);

  while ((uint32_t)(bsp_time_ms() - start) < (uint32_t)ms)
  {
    if (bsp_mpu6050_read(&raw) == 0u)
    {
      for (i = 0; i < 3u; i++)
      {
        sum_g[i]   += (int64_t)raw.gyro[i];
        sumsq_g[i] += (int64_t)raw.gyro[i] * (int64_t)raw.gyro[i];
        sum_a[i]   += (int64_t)raw.acc[i];
        sumsq_a[i] += (int64_t)raw.acc[i] * (int64_t)raw.acc[i];
      }
      sum_temp += raw.temp_raw;
      n++;
    }
    bsp_time_delay_ms(IMU_PERIOD_MS);
  }

  *samples = n;

  if (n < IMU_CALIB_MIN_SAMPLES)
  {
    return 1u;                      /* 读传感器一直失败 */
  }

  for (i = 0; i < 3u; i++)
  {
    double mean_g = (double)sum_g[i] / (double)n;
    double var_g  = (double)sumsq_g[i] / (double)n - mean_g * mean_g;
    double mean_a = (double)sum_a[i] / (double)n;
    double var_a  = (double)sumsq_a[i] / (double)n - mean_a * mean_a;
    double sd_g;
    double sd_a;

    if (var_g < 0.0) { var_g = 0.0; }
    if (var_a < 0.0) { var_a = 0.0; }

    sd_g = sqrt(var_g) / (double)IMU_GYRO_LSB_PER_DPS;   /* LSB -> dps   */
    sd_a = sqrt(var_a) / (double)IMU_ACC_LSB_PER_G;      /* LSB -> g     */

    if (sd_g > worst_gyro_sd) { worst_gyro_sd = sd_g; }
    if (sd_a > worst_acc_sd)  { worst_acc_sd  = sd_a;  }

    bias[i] = (int16_t)(sum_g[i] / (int32_t)n);
  }

  *noise_dps = (float)worst_gyro_sd;
  *acc_g     = (float)worst_acc_sd;
  *temp_c    = ((float)sum_temp / (float)n) / MPU_TEMP_LSB_PER_DEG + MPU_TEMP_OFFSET_C;

  /* 窗口内的平均加速度方向（单位化，静止时指向天）。
   * 剑竖直（剑尖朝下）时，把它取反就是剑身 blade —— 这是自动标定轴向的依据。 */
  {
    double am[3];
    double amag = 0.0;

    for (i = 0; i < 3u; i++)
    {
      am[i] = (double)sum_a[i] / (double)n / (double)IMU_ACC_LSB_PER_G;
      amag += am[i] * am[i];
    }
    amag = sqrt(amag);

    if (amag > 1e-3)
    {
      for (i = 0; i < 3u; i++)
      {
        acc_dir[i] = (float)(am[i] / amag);
      }
    }
    else
    {
      for (i = 0; i < 3u; i++)
      {
        acc_dir[i] = 0.0f;
      }
    }
  }

  if (worst_gyro_sd > (double)IMU_CALIB_MAX_STD_DPS)
  {
    return 2u;                      /* 抖动 / 挥动 */
  }
  if (worst_acc_sd > (double)IMU_CALIB_MAX_ACC_STD_G)
  {
    return 3u;                      /* 在转动（含匀速转动）*/
  }

  /* 最后一道：零偏本身离谱到不可能是器件零偏。
   * 这是绕竖直轴匀速转动的唯一兜底 —— 那种转法两路方差都抓不到。 */
  for (i = 0; i < 3u; i++)
  {
    if (fabs((double)bias[i]) / (double)IMU_GYRO_LSB_PER_DPS >
        (double)IMU_CALIB_MAX_BIAS_DPS)
    {
      return 4u;
    }
  }

#if IMU_CALIB_REQUIRE_VERTICAL
  /* 可选：要求剑是竖直的。
   * 注意这是**流程保险**，不是提精度 —— 零偏和姿态本来就没关系。
   * 用窗口内的平均加速度方向（静止时朝上）和编译期剑轴点积取绝对值判断：
   *   竖着挂  -> |dot| ≈ 1
   *   横着拿  -> |dot| ≈ 0
   * 这里只判是否竖直、不判上下，所以取绝对值即可。 */
  {
    double lx = (double)SWORD_AXIS_X;
    double ly = (double)SWORD_AXIS_Y;
    double lz = (double)SWORD_AXIS_Z;
    double lmag;
    double dot;

    lmag = sqrt(lx * lx + ly * ly + lz * lz);
    if (lmag < 1e-6)
    {
      lmag = 1.0;
    }

    dot = fabs(lx * (double)acc_dir[0] + ly * (double)acc_dir[1] +
               lz * (double)acc_dir[2]) / lmag;
    if (dot < (double)IMU_CALIB_VERTICAL_TOL)
    {
      return 5u;                    /* 剑不是竖着的 */
    }
  }
#endif

  return 0u;
}

/* -------------------------------------------------------------------------- */

uint8_t bsp_mpu6050_calibrate(uint16_t ms)
{
  int16_t  bias[3] = {0, 0, 0};
  float    sd = 0.0f;
  float    ag = 0.0f;
  float    tc = 0.0f;
  float    bmax = 0.0f;
  float    acc_dir[3] = {0.0f, 0.0f, 0.0f};
  uint16_t n  = 0;
  uint8_t  attempt;
  uint8_t  rc;
  uint8_t  i;

  g_mpu_calib_attempts  = 0;
  g_mpu_calib_result    = BSP_MPU_CALIB_NONE;
  g_mpu_calib_noise_dps = 0.0f;
  g_mpu_calib_acc_g     = 0.0f;
  g_mpu_calib_samples   = 0;
  g_mpu_calib_temp_c    = 0;

#if (IMU_CALIB_POLICY == IMU_CALIB_POLICY_STORED_FIRST)
  /* 启动快模式：直接用上次存好的，不测 */
  if (bsp_mpu6050_bias_load() == 0u)
  {
    g_mpu_calib_result = BSP_MPU_CALIB_STORED;
    ESP_LOGW(TAG, "calib policy=STORED_FIRST, using stored bias %d/%d/%d "
                  "(temperature drift not compensated)",
             (int)bsp_mpu6050_gyro_bias[0],
             (int)bsp_mpu6050_gyro_bias[1],
             (int)bsp_mpu6050_gyro_bias[2]);
    return g_mpu_calib_result;
  }
#endif

  for (attempt = 1u; attempt <= (uint8_t)IMU_CALIB_RETRY; attempt++)
  {
    g_mpu_calib_attempts = attempt;

    ESP_LOGW(TAG, "calibration window %u/%u -- KEEP THE BOARD STILL for %u ms ...",
             (unsigned)attempt, (unsigned)IMU_CALIB_RETRY, (unsigned)ms);

    rc = measure_window(ms, bias, &sd, &ag, &n, &tc, acc_dir);

    g_mpu_calib_noise_dps = sd;
    g_mpu_calib_acc_g     = ag;
    g_mpu_calib_samples   = n;
    g_mpu_calib_temp_c    = (int16_t)tc;

    bmax = 0.0f;
    for (i = 0; i < 3u; i++)
    {
      float ab = fabsf((float)bias[i]) / IMU_GYRO_LSB_PER_DPS;
      if (ab > bmax) { bmax = ab; }
    }

    if (rc == 0u)
    {
      /* 通过：采用并持久化，下次万一测不成还能兜底 */
      bsp_mpu6050_gyro_bias[0] = bias[0];
      bsp_mpu6050_gyro_bias[1] = bias[1];
      bsp_mpu6050_gyro_bias[2] = bias[2];
      g_mpu_calib_result = BSP_MPU_CALIB_FRESH;

      ESP_LOGI(TAG, "calibrated OK: bias = %d / %d / %d LSB  "
                    "(gyro noise %.2f dps, acc noise %.4f g, %u samples, %.1f C)",
               (int)bias[0], (int)bias[1], (int)bias[2],
               sd, ag, (unsigned)n, tc);

      (void)bsp_mpu6050_bias_save();

#if SWORD_AXIS_AUTOCAL
      /* 顺手把剑身轴向也标定掉。
       * 原理：剑竖直、剑尖朝下时，窗口内平均加速度朝上；
       *       取反得到剑身 blade（柄 -> 尖）。
       * 只在"剑尖朝下"时测（与编译期 blade 的点积 >= 阈值），
       * 目的是防止倒着挂把方向录反。 */
      {
        float blade_dir[3];
        float dot;
        uint8_t k;

        for (k = 0; k < 3u; k++)
        {
          blade_dir[k] = -acc_dir[k];
        }

        dot = SWORD_AXIS_X * blade_dir[0]
            + SWORD_AXIS_Y * blade_dir[1]
            + SWORD_AXIS_Z * blade_dir[2];

        if (dot >= SWORD_AXIS_AUTOCAL_MIN_DOT)
        {
          bsp_sword_axis[0]    = blade_dir[0];
          bsp_sword_axis[1]    = blade_dir[1];
          bsp_sword_axis[2]    = blade_dir[2];
          bsp_sword_axis_valid = 1u;

          ESP_LOGI(TAG, "sword axis MEASURED: (%.4f, %.4f, %.4f)  [dot=%.3f]",
                   blade_dir[0], blade_dir[1], blade_dir[2], dot);

          (void)bsp_mpu6050_axis_save();
        }
        else
        {
          /* 报"离竖直还有多少度"，一眼看出是平放着还是斜着 */
          float dot_clamped = dot;
          float from_vert;

          if (dot_clamped > 1.0f)  { dot_clamped = 1.0f;  }
          if (dot_clamped < -1.0f) { dot_clamped = -1.0f; }
          from_vert = acosf(dot_clamped) * 57.29578f;

          ESP_LOGI(TAG, "sword axis NOT measured: sword is %.0f deg away from "
                        "vertical (need < %.0f deg, dot=%.3f). Keep the blade "
                        "vertical and still to calibrate it.",
                   from_vert, acosf(SWORD_AXIS_AUTOCAL_MIN_DOT) * 57.29578f, dot);
        }
      }
#endif

      return g_mpu_calib_result;
    }

    if (rc == 1u)
    {
      ESP_LOGE(TAG, "window %u: only %u samples collected, sensor read is failing",
               (unsigned)attempt, (unsigned)n);
    }
    else if (rc == 2u)
    {
      ESP_LOGW(TAG, "window %u: BOARD IS SHAKING (gyro stddev %.2f dps > %.2f), retry",
               (unsigned)attempt, sd, IMU_CALIB_MAX_STD_DPS);
    }
    else if (rc == 3u)
    {
      ESP_LOGW(TAG, "window %u: BOARD IS ROTATING (acc stddev %.4f g > %.4f), retry",
               (unsigned)attempt, ag, IMU_CALIB_MAX_ACC_STD_G);
    }
    else if (rc == 5u)
    {
      ESP_LOGW(TAG, "window %u: sword is NOT VERTICAL and IMU_CALIB_REQUIRE_VERTICAL=1, retry",
               (unsigned)attempt);
    }
    else
    {
      /* 绕竖直轴匀速转动是唯一两路方差都抓不到的情况，靠幅值兜底 */
      ESP_LOGW(TAG, "window %u: bias %.1f dps is absurd (limit %.0f) -- the sword "
                    "was probably turning during calibration, retry",
               (unsigned)attempt, bmax, IMU_CALIB_MAX_BIAS_DPS);
    }
  }

  /* 全失败了：先看有没有存过的值 */
  if (bsp_mpu6050_bias_load() == 0u)
  {
    g_mpu_calib_result = BSP_MPU_CALIB_STORED;
    ESP_LOGW(TAG, "all %u attempts failed, falling back to STORED bias %d / %d / %d",
             (unsigned)IMU_CALIB_RETRY,
             (int)bsp_mpu6050_gyro_bias[0],
             (int)bsp_mpu6050_gyro_bias[1],
             (int)bsp_mpu6050_gyro_bias[2]);
    return g_mpu_calib_result;
  }

  /* 连兜底都没有：宁可置 0（不扣零偏），也不要留一个错误的偏移 */
  bsp_mpu6050_gyro_bias[0] = 0;
  bsp_mpu6050_gyro_bias[1] = 0;
  bsp_mpu6050_gyro_bias[2] = 0;
  g_mpu_calib_result = BSP_MPU_CALIB_NONE;

  ESP_LOGE(TAG, "calibration FAILED and no stored value -- running with ZERO bias "
                "(gestures may be less accurate)");
  return g_mpu_calib_result;
}
