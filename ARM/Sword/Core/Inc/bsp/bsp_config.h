/**
  ******************************************************************************
  * @file    bsp_config.h
  * @brief   全局可调参数总入口 —— 轴标定、灯珠布局、动作阈值、音效曲目号。
  *
  *          原则：改参数只改这个文件，算法代码一行都不用动。
  *          所有阈值都是「标定量」，可以在 Keil Watch 里配合特征值现场调。
  ******************************************************************************
  */

#ifndef __BSP_CONFIG_H
#define __BSP_CONFIG_H

#ifdef __cplusplus
extern "C" {
#endif

/* ==========================================================================
 * 一、剑身坐标系（安装标定）
 *
 * 实测：剑身竖直向下时，传感器 +Y 也竖直向下；剑尖朝 +Y。
 * 因此「柄 -> 尖」的轴向 L̂ = (0, 1, 0)。
 * 以后换板、换装配方向，只改这三个数（内部会自动归一化）。
 * ========================================================================== */
#define SWORD_AXIS_X            0.0f
#define SWORD_AXIS_Y            1.0f
#define SWORD_AXIS_Z            0.0f

/* ==========================================================================
 * 二、灯珠布局
 *
 * 41 颗是一条 U 形折返的灯带（实物顺序，不能按"剑身位置"直接当数组下标）：
 *
 *   LED[0  .. 21]  左侧：0 在靠近剑柄处 -> 21 正好在剑尖
 *   LED[22 .. 40]  右侧：22 在靠近剑尖处 -> 40 回到靠近剑柄
 *
 * 所以灯效一律在「剑身位置空间」里渲染（0 = 剑柄，21 = 剑尖），
 * 由 bsp_ws2812_commit() 把位置映射到两侧真实下标，两侧自动镜像。
 * ========================================================================== */
#define WS2812_LED_NUM          41      /* 总颗数 */
#define WS2812_LEFT_NUM         22      /* 左侧颗数：LED[0..21]       柄->尖 */
#define WS2812_RIGHT_NUM        19      /* 右侧颗数：LED[22..40]      尖->柄 */

/* 剑身方向的位置格数：0 = 剑柄，BLADE_POS_NUM-1 = 剑尖 */
#define BLADE_POS_NUM           22

/* 复位低电平槽数：50 * 1.25us = 62.5us > WS2812B 要求的 50us */
#define WS2812_RESET_SLOTS      50

/* PWM 占空比槽值（TIM3: 72MHz / (0+1) / (89+1) = 800kHz，1 槽 = 1.25us） */
#define WS2812_T0H_SLOTS        29      /* 0.36us，数据 0 */
#define WS2812_T1H_SLOTS        58      /* 0.72us，数据 1 */

/* 全局亮度上限 0..255。
 * 41 颗全白、亮度 255 约 41*3*20mA = 2.46A，18650 直供别拉满。
 * 实测按 100 走（约 1A），要更亮先确认电池和线材扛得住。 */
#define WS2812_MAX_BRIGHTNESS   100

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
 * 判定用的特征值会挂在全局变量里，Keil Debug -> Watch 直接看：
 *   g_imu              姿态与分解结果
 *   g_gest_feat_thrust / cloud / lift   三招的归一化强度（>1.0 即达标）
 *   g_gest_last_id     最近一次识别的动作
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
/* 撩：起手红，剑尖处冲成白 */
#define FX_COLOR_LIFT_R         255
#define FX_COLOR_LIFT_G         40
#define FX_COLOR_LIFT_B         40

/* ==========================================================================
 * 六、JQ8900 音效
 *
 * 曲目号 = SPI FLASH 里的 5 位数字文件名（00001.mp3 -> 1）。
 * 改之前先确认 FLASH 里的实际文件名，这里只是占位默认值。
 * ========================================================================== */
#define JQ8900_DISK_FLASH       0x02    /* 01=UDISK 02=SPI FLASH 03=SD */
#define JQ8900_VOLUME           20      /* 0..30 */
#define JQ8900_BOOT_DELAY_MS    800     /* 模块上电起振时间 */

#define SFX_TRACK_THRUST        1
#define SFX_TRACK_CLOUD         2
#define SFX_TRACK_LIFT          3
#define SFX_TRACK_BOOT          4       /* 上电自检音，没有就改成 0 关掉 */

/* 上电灯珠自检：逐颗点亮检查 41 颗有没有虚焊/接反。0 = 关闭 */
#define WS2812_SELFTEST_ENABLE  1
#define WS2812_SELFTEST_STEP_MS 25

#ifdef __cplusplus
}
#endif

#endif /* __BSP_CONFIG_H */
