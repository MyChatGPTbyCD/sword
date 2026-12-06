/**
  ******************************************************************************
  * @file    bsp_config.h
  * @brief   ESP32-S3 版全局可调参数总入口 —— 引脚、灯珠布局、动作阈值。
  *
  *          原则和 ARM 版一致：**改参数只改这个文件，算法代码一行都不用动。**
  ******************************************************************************
  */

#ifndef __BSP_CONFIG_H
#define __BSP_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * 零、引脚分配（ESP32-S3-WROOM-1-N16R8）
 *
 * ！！！N16R8 有五个脚是废的，别往上接东西 ！！！
 *   GPIO26~GPIO32  -> 片内 Quad SPI Flash
 *   GPIO33~GPIO37  -> Octal SPI PSRAM（R8 = 8MB 八线，占满这 5 个）
 * 另外这几个有特殊用途，默认也别动：
 *   GPIO19/20 -> 原生 USB D-/D+
 *   GPIO43/44 -> UART0 日志口
 *   GPIO0     -> BOOT 按键（strapping）
 *   GPIO3/45/46 -> 其他 strapping
 *
 * 实际可用：0~18, 21~25, 38~42, 47, 48
 * ========================================================================== */

/* 灯带数据脚。成品最小系统板一般把板载 RGB 灯接在 48；
 * 如果你的板子不亮，按顺序改试 38 / 21 / 47 —— 只改这一行。 */
#define WS2812_GPIO             48

/* MPU6050 软件 I2C（用的是 ESP-IDF 硬件 I2C 外设，只是脚可以随便选） */
#define IMU_I2C_SDA_GPIO        4
#define IMU_I2C_SCL_GPIO        5
#define IMU_I2C_PORT            I2C_NUM_0
#define IMU_I2C_HZ              400000      /* 200Hz 采样必须 400kHz */

/* ==========================================================================
 * 一、剑身坐标系（安装标定）
 *
 * 实测（沿用 ARM 版标定）：剑身竖直向下时，传感器 +Y 也竖直向下；剑尖朝 +Y。
 * 换板、换装配方向只改这三个数（内部自动归一化）。
 * ========================================================================== */
#define SWORD_AXIS_X            0.0f
#define SWORD_AXIS_Y            1.0f
#define SWORD_AXIS_Z            0.0f

/* ==========================================================================
 * 二、灯珠布局
 *
 *   WS2812_LAYOUT_U41     41 颗 U 形折返（正式形态）
 *       LED[0  .. 21]  左侧：0 靠近剑柄 -> 21 正好在剑尖
 *       LED[22 .. 40]  右侧：22 靠近剑尖 -> 40 回到靠近剑柄
 *   WS2812_LAYOUT_LINEAR  直线 N 颗（单颗板载灯 / 测试用）
 *
 * 灯效一律在「剑身位置空间」渲染（0 = 剑柄，21 = 剑尖），
 * 由 bsp_ws2812_commit() 映射到真实灯珠；多个位置落到同一颗时取最大值合并。
 * ========================================================================== */
#define WS2812_LAYOUT_U41       0
#define WS2812_LAYOUT_LINEAR    1

/* ★ 现在先用板载单颗灯验证链路，焊满 41 颗后改成 WS2812_LAYOUT_U41 */
#define WS2812_LAYOUT           WS2812_LAYOUT_LINEAR

#if (WS2812_LAYOUT == WS2812_LAYOUT_U41)
  #define WS2812_LED_NUM        41    /* 总颗数 */
  #define WS2812_LEFT_NUM       22    /* 左侧：LED[0..21]   柄->尖 */
  #define WS2812_RIGHT_NUM      19    /* 右侧：LED[22..40]  尖->柄 */
#else
  #define WS2812_LED_NUM        1     /* ★ 焊了几颗就填几颗 */
  #define WS2812_LEFT_NUM       WS2812_LED_NUM
  #define WS2812_RIGHT_NUM      0
#endif

/* 剑身方向的位置格数：0 = 剑柄，BLADE_POS_NUM-1 = 剑尖。
 * 这个数和物理灯珠数无关 —— 灯效永远按 22 个位置渲染。 */
#define BLADE_POS_NUM           22

/* ---- WS2812B 时序（RMT 用，单位 ns）----
 * 20MHz 分辨率下 1 tick = 50ns，下面四个值都是 50 的整数倍，不丢精度。
 * T0H + T0L = T1H + T1L = 1250ns，正好是标准 1.25us 位周期。 */
#define WS2812_T0H_NS           400     /* 数据 0 高电平 */
#define WS2812_T0L_NS           850
#define WS2812_T1H_NS           800     /* 数据 1 高电平 */
#define WS2812_T1L_NS           450
#define WS2812_RESET_US         90      /* 帧尾复位低电平 > 50us */

/* RMT 通道分辨率。20MHz -> 1 tick = 50ns（见上面四个宏） */
#define WS2812_RMT_RES_HZ       (20 * 1000 * 1000)

/* 发送完成等待上限。41 颗一帧约 1.03ms，给 20ms 很宽裕 */
#define WS2812_TX_TIMEOUT_MS    20

/* 全局亮度上限 0..255 */
#if (WS2812_LAYOUT == WS2812_LAYOUT_U41)
  /* 41 颗全白、亮度 255 约 41*3*20mA = 2.46A，18650 直供别拉满 */
  #define WS2812_MAX_BRIGHTNESS 100
#else
  /* 单颗 / 少量灯珠，每颗满打满算 60mA，直接放满 */
  #define WS2812_MAX_BRIGHTNESS 255
#endif

/* 上电灯珠自检：逐颗点亮检查有没有虚焊/接反。0 = 关闭 */
#define WS2812_SELFTEST_ENABLE  1
#define WS2812_SELFTEST_STEP_MS 25

/* ==========================================================================
 * 三、MPU6050
 * ========================================================================== */
#define IMU_I2C_ADDR7           0x68    /* 兼容片也在此地址；WHO_AM_I 可能是 0x74 */
#define IMU_SAMPLE_HZ           200     /* 采样率，需要 I2C 400kHz 才撑得住 */
#define IMU_PERIOD_MS           (1000 / IMU_SAMPLE_HZ)

#define IMU_GYRO_FS_DPS         2000    /* ±2000 dps -> 16.4 LSB/(°/s) */
#define IMU_ACC_FS_G            8       /* ±8g       -> 4096 LSB/g */
#define IMU_GYRO_LSB_PER_DPS    16.4f
#define IMU_ACC_LSB_PER_G       4096.0f

#define IMU_CALIB_MS            1000    /* 上电静止标定「陀螺零偏」的时长 */

/* 重力低通：系数 = 1/2^SHIFT。SHIFT=5 -> α=1/32、200Hz 下 τ≈160ms。
 * 动作只有 50~150ms，这个 τ 保证挥剑的瞬间不会把重力基准带跑。
 * 注意：加速度绝对不能扣「固定零偏」——重力是本算法唯一的绝对参考系。 */
#define IMU_GRAV_LPF_SHIFT      5

/* ==========================================================================
 * 四、动作阈值（标定量）
 *
 * 单位：角速度 dps、加速度 g。
 * 特征值都挂在全局变量里，串口日志 / 调试器直接看：
 *   g_imu                              姿态与分解结果
 *   g_gest_feat_thrust / cloud / lift  三招的归一化强度（>1.0 即达标）
 *   g_gest_last_id                     最近一次识别的动作
 * ========================================================================== */

/* ---- 刺：沿剑身向尖的一次爆发 ---- */
#define THRUST_ACC_TH_G         1.00f   /* 沿剑身的动态加速度门限 */
#define THRUST_LEVEL_TOL        0.50f   /* 剑身须近水平：|L·ĝ| < 此值（0.5 ≈ 偏离竖直 60°）*/
#define THRUST_STEADY_DPS       150.0f  /* 垂直剑身方向的角速度上限（排除挥砍/撩）*/

/* ---- 云：剑身在水平面内移动 ----
 * 「余量」在这里：不要求完美水平，只要水平分量占比超过 CLOUD_HORIZ_RATIO 就算。
 * 0.60 约等于允许 53° 的偏斜；觉得太松就加到 0.75，太紧就降到 0.45。 */
#define CLOUD_TIPV_TH           300.0f  /* 剑尖线速度下限（ω×L 的模，单位 dps）*/
#define CLOUD_HORIZ_RATIO       0.60f   /* 水平分量 / 总速度 —— 核心标定量 */
#define CLOUD_TILT_TOL          0.85f   /* 剑身不能接近竖直：|L·ĝ| < 此值 */

/* ---- 撩：剑尖向上走 ----
 * 同样留余量：竖直向上分量占比超过 LIFT_VERT_RATIO 就算，不要求笔直朝上。 */
#define LIFT_TIPV_TH            300.0f  /* 剑尖向上速度下限 */
#define LIFT_VERT_RATIO         0.60f   /* 向上分量 / 总速度 —— 核心标定量 */

/* ---- 防误触与冷却 ---- */
#define GEST_ARM_DELAY_MS       800     /* 上电/复位后静默 800ms 才开始判动作 */
#define GEST_COOLDOWN_MS        200     /* 同一招 200ms 内不重复触发 */
#define GEST_CONFIRM_SAMPLES    2       /* 连续多少拍达标才算数（200Hz -> 10ms）*/

/* ==========================================================================
 * 五、灯效
 * ========================================================================== */
#define FX_RENDER_PERIOD_MS     16      /* 渲染节拍 ≈ 60fps */
#define FX_THRUST_MS            140     /* 刺：白爆闪 */
#define FX_CLOUD_MS             260     /* 云：色块横扫 */
#define FX_LIFT_MS              320     /* 撩：红->白彗星从柄冲向尖 */
#define FX_BREATH_MS            2400    /* 待机呼吸一个完整周期 */

/* 待机底光（青莲青） */
#define FX_COLOR_IDLE_R         0
#define FX_COLOR_IDLE_G         180
#define FX_COLOR_IDLE_B         255
/* 刺：纯白 */
#define FX_COLOR_THRUST_R       255
#define FX_COLOR_THRUST_G       255
#define FX_COLOR_THRUST_B       255
/* 云：青紫 */
#define FX_COLOR_CLOUD_R        120
#define FX_COLOR_CLOUD_G        60
#define FX_COLOR_CLOUD_B        255
/* 撩：起手红，剑尖处冲成粉白 */
#define FX_COLOR_LIFT_R         255
#define FX_COLOR_LIFT_G         40
#define FX_COLOR_LIFT_B         40

/* ==========================================================================
 * 六、音效
 *
 * ESP32 版暂时**没有音频硬件**（JQ8900 先不接）。
 * bsp_audio.c 是一个空实现：只打日志不发声，接口保留。
 * 以后接 I2S 功放或把 JQ8900 接回来，只改 bsp_audio.c，上层一行不用动。
 *
 * 现在动作对不对靠**串口日志**看：
 *   I (xxxx) sword: gesture THRUST  (feat=1.32)
 * ========================================================================== */

/* 1 = 打日志模拟放音，0 = 完全静默 */
#define SFX_LOG_ENABLE          1

/* 三招顺序号（想改对应关系只动这三行） */
#define SFX_TRACK_THRUST        1       /* 刺 */
#define SFX_TRACK_CLOUD         2       /* 云 */
#define SFX_TRACK_LIFT          3       /* 撩 */

/* 上电提示音。0 = 不播 */
#define SFX_TRACK_BOOT          0

/* ==========================================================================
 * 七、调参日志
 *
 * 每隔 TUNE_LOG_PERIOD_MS 往串口打一行：
 *   tilt=姿态  T/C/L=本拍三招强度  peak=上电以来最大强度  fire=累计触发数
 *
 * 判断阈值松紧的读法：
 *   做一个刺，peak 只有 0.6      -> THRUST_ACC_TH_G 定高了，往下调
 *   不做动作，静止时值就接近 1.0 -> 阈值定低了，往上调
 * ========================================================================== */
#define TUNE_LOG_ENABLE         1
#define TUNE_LOG_PERIOD_MS      500

#ifdef __cplusplus
}
#endif

#endif /* __BSP_CONFIG_H */
