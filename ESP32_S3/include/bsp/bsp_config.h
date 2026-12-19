/**
  ******************************************************************************
  * @file    bsp_config.h
  * @brief   ESP32-S3 版全局可调参数总入口 —— 引脚、灯珠布局、动作阈值。
  *
  *          原则：**改参数只改这个文件，算法代码一行都不用动。**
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
 * 2026-12-15 符号约定理顺（ESP32-S3 主线）：
 *   - 加速度计静止时输出的是**向上**的比力（+1g 指天）。app_imu 里把它低通、
 *     单位化后叫 `up`，就是真实向上。
 *   - 剑身轴 `blade` 是**从剑柄指向剑尖**的单位向量。当前装法：
 *     模块 +Y 指向剑尖（竖直向下）→ blade = (0, 1, 0)。
 *   - 姿态 tilt = -dot(blade, up)：剑尖朝下 = +1，剑尖朝上 = -1，水平 = 0。
 *   - 剑尖相对速度 tipv = ω × blade = 剑尖线速度 ÷ 剑长。
 *   - 换板、换装配方向只改这三个数（内部自动归一化）；改完要重标 NVS 里的
 *     轴向（旧记录会因 magic 升级失效）。
 *
 * ⚠️ 轴向自标定的门限用的是**带符号**点积（dot ≥ 0.90），比较对象是
 *    「竖直静止时加速度计朝上、取反后得到的 blade」与编译期 blade：
 *    只有剑尖朝下才测，倒着挂不测。判方向：竖直拿着看串口 tilt，
 *    剑尖朝下时必须是 **+1.00**。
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

/* ★ 2026-12-14：到货的是 200 颗/米 的 5V 灯带，先用 LINEAR；
 *   41 颗 U 形那套已作废（代码留着，等真正折返的拓扑定了再用）。 */
#define WS2812_LAYOUT           WS2812_LAYOUT_LINEAR

#if (WS2812_LAYOUT == WS2812_LAYOUT_U41)
  #define WS2812_LED_NUM        41    /* 总颗数 */
  #define WS2812_LEFT_NUM       22    /* 左侧：LED[0..21]   柄->尖 */
  #define WS2812_RIGHT_NUM      19    /* 右侧：LED[22..40]  尖->柄 */
#else
  #define WS2812_LED_NUM        200   /* ★ 到货 200 颗/米；实际几颗就填几颗 */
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
  /* 200 颗全白 255 = 12A / 60W，绝对不可能；
   * 硬件共识（Shared DataBase/硬件设计共识.md §2）定的上限是 35/255 ≈ 1.6A。 */
  #define WS2812_MAX_BRIGHTNESS 35
#endif

/* 上电灯珠自检：逐颗点亮检查有没有虚焊/接反。0 = 关闭 */
#define WS2812_SELFTEST_ENABLE  1
#define WS2812_SELFTEST_STEP_MS 25

/* ==========================================================================
 * ★ 台架测试模式（2026-12-14，V0.1 上灯带验证用）
 *
 * 下面两个开关**只开一个**（都开时 PROBE3 优先）：
 *
 *   WS2812_PROBE3_ENABLE      只点三颗：第 1 颗=红、中间=绿、最后=蓝，其余全灭。
 *                             用来回答：数据通不通 / 颗数对不对 / 方向对不对
 *   WS2812_PROBE_FLOW_ENABLE  流水灯：一个带尾迹的光点从第 0 颗跑到最后一颗，
 *                             每跑完一圈换一种颜色（红→绿→蓝），
 *                             三圈把 200 颗 × 三个颜色通道都点一遍
 *
 * 两种模式都会在 app_init 里**停住**（不读 IMU、不做标定、不跑灯效）。
 * 测完把两个宏都改回 0 重新烧，才回到正常固件。
 *
 * 亮度：正常固件受 WS2812_MAX_BRIGHTNESS（35）限制；流水灯同时最多只亮 TAIL 颗，
 *       所以单独放开到 FLOW_BRIGHTNESS（200）——
 *       6 颗 × 最多 60mA = 0.36A，18650 供电没问题。
 * ========================================================================== */
#define WS2812_PROBE3_ENABLE        0
#define WS2812_PROBE_FLOW_ENABLE    0
#define WS2812_PROBE_FLOW_STEP_MS   20      /* 光点前进一格的间隔（一帧本身约 6ms） */
#define WS2812_PROBE_FLOW_TAIL      6       /* 尾迹长度，含最亮的那颗 */
#define WS2812_PROBE_FLOW_BRIGHTNESS 200    /* 流水灯的亮度上限（0..255） */

/* ==========================================================================
 * 2.5 TFT 圆屏（1.28 寸 GC9A01，240x240，SPI）—— 2026-12-19 台架测试
 *
 * 实物：蓝色方形 PCB + 圆形屏幕，8 针：
 *   GND VCC SCL SDA RES DC CS BLK
 * 控制芯片 GC9A01，SPI mode 0，RGB565。屏的 SCL/SDA 是 SPI 时钟/数据
 * （SDA 即 MOSI），不是 MPU6050 的 I2C。
 *
 * 选脚避开了：GPIO4/5（MPU I2C）、GPIO15/16/17（以后 I2S）、
 * GPIO26~37（Flash/PSRAM）、GPIO19/20（USB）、GPIO43/44（UART0）、
 * GPIO0/3/45/46（strapping）。
 *
 * 两个运行模式（TFT_DEMO_ENABLE 优先）：
 *   TFT_DEMO_ENABLE=1                       独立测屏：main() 只跑屏幕轮播，
 *                                           不启动 IMU、灯带、音频、NVS。
 *   TFT_DEMO_ENABLE=0 && TFT_SLIDESHOW_ENABLE=1
 *                                           正常固件 + 低优先级屏幕轮播任务；
 *                                           IMU、灯带照常跑。
 *   两个都 0                                完全不启动屏幕。
 * 屏幕任务在 app_init 前创建，避免屏幕在 200 颗灯自检期间黑着。
 * ========================================================================== */
#define TFT_DEMO_ENABLE           0
#define TFT_SLIDESHOW_ENABLE      1
#define TFT_DEMO_SLIDE_MS         3000
#define TFT_SPI_HOST              SPI2_HOST
#define TFT_PIN_SCLK              12
#define TFT_PIN_MOSI              11
#define TFT_PIN_CS                10
#define TFT_PIN_DC                9
#define TFT_PIN_RST               8
#define TFT_PIN_BLK               7
#define TFT_SPI_HZ                (40 * 1000 * 1000)
#define TFT_MADCTL                0x48  /* BGR + X mirror；画面方向/镜像不对只改这个 */
#define TFT_INVERT_COLORS         1     /* 1 = 发送 INVON (0x21) */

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

#define IMU_CALIB_MS            1000    /* 一轮静止标定「陀螺零偏」的时长 */

/* ---- 零偏标定策略 ----
 *
 * 为什么每次上电都要测，而不是把零偏存进 Flash 用一辈子：
 *   MEMS 陀螺的零偏**不是常数** —— 出厂初始值单个器件就能差到 ±20 dps，
 *   温度每变 1°C 再漂几个 0.0x dps，每次上电零位也会变一点。
 *   一次标定存下来，换个温度用大概率比现场测的更差。
 *   所以工业上（PX4 / Betaflight / ST 官方做法）都是上电静止标定。
 *
 * 但"每次都测"必须先解决**采到运动**的问题：你上电时正好把剑拿起来，
 * 1 秒窗口里采到 100 dps 的运动，零偏就被写成 +100，之后三招全错，
 * 而且完全静默没有报错。所以这里加了标准差检测 + 重试 + NVS 兜底。
 *
 *   IMU_CALIB_POLICY_MEASURE_FIRST  每次现场测（失败才用旧值）—— 最准，默认
 *   IMU_CALIB_POLICY_STORED_FIRST   优先用存好的（没有才测）—— 启动快，但受温漂影响
 */
#define IMU_CALIB_POLICY_MEASURE_FIRST  0
#define IMU_CALIB_POLICY_STORED_FIRST   1
#define IMU_CALIB_POLICY                IMU_CALIB_POLICY_MEASURE_FIRST

/* ---- 商品模式：玩家零操作 ----
 *
 * 这把剑是要卖的。让玩家开机时"把剑竖直举 1 秒"是设计失败：
 * 会有人晃、会有人倒着举、会有人在挥动中开机 —— 而且出问题玩家不知道。
 *
 * 所以校准的归属重新划分：
 *
 *   剑身轴向 L̂  = 机械安装量，一颗芯片焊上去就固定
 *                 -> 工厂产线标定一次，写进 NVS，永久有效
 *   陀螺零偏     = 电学量，随温度漂
 *                 -> 工厂标定一次 + 运行时自动跟踪（见下面 IMU_BIAS_AUTOZERO_*）
 *
 * 判断依据：NVS 里既有零偏又有轴向 = "已标定"，开机直接可用，
 *           连红灯都不亮，绿灯闪一下就进待机。
 *           只有没标定过的板子（开发板 / 工厂新模式）才会走上电标定流程。
 */
#define IMU_FACTORY_CALIB_SKIP_BOOT     1

/* ---- 运行时零偏自动跟踪 ----
 *
 * 剑大部分时间是静止的（插在架子上、放桌上、挂墙上）。
 * 只要检测到连续静止，就用这段时间的均值悄悄刷新零偏，玩家完全无感。
 *
 * 为什么这个判据比开机标定更可靠：
 *   开机标定用的是"方差"，抓不到匀速转动；
 *   这里用的是"瞬时偏离当前零偏超过 1.5 dps 就算在动"，
 *   匀速转动时读数不等于 0，一样能抓住。
 *
 * 更新方式是"整段替换"而不是增量微调：400 拍（2 秒）的均值，
 * 噪声已经很小，直接替换比慢速 IIR 收敛快且不会有累积误差。
 * 不加电/不掉电时不会写 NVS，零额外磨损。
 */
#define IMU_BIAS_AUTOZERO_ENABLE        1
#define IMU_BIAS_AUTOZERO_STILL_DPS     1.5f   /* 单拍偏离阈值（dps） */
#define IMU_BIAS_AUTOZERO_SAMPLES       400    /* 连续多少拍静止才刷新（200Hz -> 2s） */

/* 检测到板子在动就重测，最多几轮（每轮 IMU_CALIB_MS）*/
#define IMU_CALIB_RETRY             3

/* 判定"静止"的门槛：标定窗口内陀螺读数的标准差上限（dps）。
 * MPU6050 静止噪声约 0.1~0.3 dps，2.0 意味着允许轻微手抖，
 * 但只要真的在挥动（几十 dps）就会被打回。 */
#define IMU_CALIB_MAX_STD_DPS       2.0f

/* 加速度标准差上限（g）。
 * 为什么光看陀螺不够：**标准差只能抓抖动，抓不到匀速转动**。
 * 你慢慢把剑转一圈，窗口内陀螺读数很平滑（方差小）、均值却很大，
 * 会被误判成"静止"然后采到一个巨大的零偏。
 * 而转动会改变重力方向 → 加速度向量变化 → 方差大。
 *
 * 门限怎么定的（实测噪声 0.004 g 下的仿真扫描）：
 *   完全静止   0.004 g     手抖 3 dps   0.015 g
 *   转动  8 dps  0.041 g    转动 15 dps  0.075 g
 * 取 0.020 的边界在 4~5 dps 左右：真静止能过，明显在转就打回。
 *
 * ⚠️ 已知盲区：**绕竖直轴（重力方向）匀速转动时这个判据也失效** ——
 *    那种转法重力方向不变，加速度纹丝不动；陀螺也只看到一根恒定角速度，
 *    在数学上和零偏完全一样，单窗口算法无法区分。
 *    实际手持不可能做到 1 秒完美匀速，所以概率很低；
 *    真踩到了靠下面 IMU_CALIB_MAX_BIAS_DPS 那道兜底。 */
#define IMU_CALIB_MAX_ACC_STD_G     0.020f

/* 最后一道兜底：测出来的零偏本身离谱到不可能是器件零偏。
 * MPU6050 出厂零偏按 ±20 dps 量级算，100 dps 远远超出任何正常器件，
 * 只可能是"标定时剑在转"。命中就判失败重测。 */
#define IMU_CALIB_MAX_BIAS_DPS      100.0f

/* ---- 标定期间的灯语 ----
 * 整条剑刷红 = "正在标定，别动"
 * 变绿       = 标定成功
 * 变黄       = 没测成，用了上次存的值
 * 红闪 3 次  = 彻底失败（零偏置 0）
 *
 * 设置 0 就只看串口，不亮灯。 */
#define IMU_CALIB_LED_HINT          1

/* ---- 可选：要求标定时剑必须是竖直的 ----
 *
 * ⚠️ 先说清楚：**陀螺零偏和姿态无关**。竖直不竖直完全不影响零偏精度，
 *    陀螺只在真的转动时才输出非零，静止时朝哪个方向都一样。
 *
 * 这个开关的作用是**流程保险**，不是提精度：
 *    打开后，标定窗口内如果剑不是竖着的（|dot(blade, up)| < IMU_CALIB_VERTICAL_TOL），
 *    就判失败重测。适合"剑柄挂绳子自然垂直"这种固定流程，
 *    能防止你握着剑横着就开机、结果在一个歪姿态下标定。
 *
 * 默认 0（关）—— 平放在桌面上标定同样完全有效，而且那才是最稳的。 */
#define IMU_CALIB_REQUIRE_VERTICAL  0
#define IMU_CALIB_VERTICAL_TOL      0.90f  /* |L̂·ĝ| 要大于这个，1 = 笔直 */

/* ==========================================================================
 * 八、剑身轴向 blade 的自动标定（这才是加速度真正需要校准的东西）
 *
 * 为什么加速度零偏不用校准：
 *   acc_dyn = acc - acc_lpf 是差值，零偏在两边同时出现，精确抵消（仿真实测差值 0）
 *   tilt 用单位化的 up，40mg 零偏只造成 0.0008 的误差（≈0.05°）
 *
 * 为什么轴向 blade 必须校准：
 *   SWORD_AXIS_* 是编译期写死的 (0,1,0)。但 IMU 手工焊在板上，
 *   对位误差轻松 5~10°。而 blade 偏 θ 会直接污染三个特征：
 *
 *     θ=0°   tilt误差 0.000   刺投影损失 0.000g
 *     θ=5°   tilt误差 0.087   刺投影损失 0.008g
 *     θ=10°  tilt误差 0.174   刺投影损失 0.030g   <- 吃掉 34% 的 tilt 门限
 *     θ=20°  tilt误差 0.342   刺投影损失 0.121g
 *
 *   同样 0.0008 的 tilt 误差，blade 只要歪 0.1° 就能造成 —— 比 40mg 零偏敏感 100 倍。
 *
 * 怎么测：把剑竖直（剑尖朝下）保持静止。窗口内平均加速度指向上，
 *         取反就是 blade。单摆静止后重力方向 = 剑身轴向，这也是挂绳子的用途。
 *
 * 测得的值存进 NVS，以后每次上电先用它；编译期常数只当兜底。
 * 测歪了想重来：调 bsp_mpu6050_axis_erase()。
 * ========================================================================== */
#define SWORD_AXIS_AUTOCAL          1     /* 1 = 允许自动测量并保存 */
#define SWORD_AXIS_AUTOCAL_MIN_DOT  0.90f /* 剑要竖到 dot(blade, 编译期剑轴) 这么大才敢测
                                           * 用带符号的点积（不是绝对值）：
                                           * 只有"剑尖朝下"才测，倒着挂不测，
                                           * 免得把方向录反 */

/* 样本数太少直接判失败（读传感器一直出错时会触发）*/
#define IMU_CALIB_MIN_SAMPLES       100

/* 加速度低通：系数 = 1/2^SHIFT。SHIFT=5 -> α=1/32、200Hz 下 τ≈160ms。
 * 动作只有 50~150ms，这个 τ 保证挥剑的瞬间不会把重力参考（静止时指向天）带跑。
 * 注意：加速度绝对不能扣「固定零偏」——加速度计静止时的方向是本算法唯一的参考系。 */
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
