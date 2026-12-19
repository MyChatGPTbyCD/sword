# 青莲剑宗·光剑 — ESP32-S3 技术文稿

**版本 V1.12 ｜ 2026-12-19 ｜ 主控：ESP32-S3-WROOM-1-N16R8**

> 这份文档按「每天一次改动结束就更新」维护。母本是这个 `.md`，
> 导出 Word 用 `python tools/md2docx.py docs/ESP32-S3-V1-技术文稿.md docs/ESP32-S3-V1-技术文稿.docx`。

---

## 0 版本记录

| 版本 | 日期 | 内容 |
|---|---|---|
| V1 | 2026-12-06 | 从 STM32F103C8T6 迁移到 ESP32-S3-N16R8；三层架构重建；陀螺零偏标定（运动检测 + NVS 兜底）；剑身轴向 L̂ 自动标定；非易失存储接口预留 |
| V1.1 | 2026-12-06 | 增加启动计数器（判断存下来的标定值有多旧）；补充 §4.4「存了哪些标定数据、为什么这么存」 |
| V1.2 | 2026-12-06 | **商品化改造**：校准归属重新划分（工厂标定 + 运行时零偏自动跟踪），玩家开机零操作；新增 §4.5 |
| V1.3 | 2026-12-12 | 补记轴向自标定的门限副作用（装配偏 >26° 时永远测不到，§4.3.4）；建立多对话共享库 `Shared DataBase/`（硬件/固件两份共识文件） |
| V1.4 | 2026-12-14 | 板子与灯带到货（200 颗/米）；新增**台架探灯模式** `WS2812_PROBE3_ENABLE`（只点首/中/尾三颗）；`WS2812_LED_NUM` 1→200、亮度上限 255→35；新增 §6.5 |
| V1.5 | 2026-12-14 | **首板上电验证通过**：COM 口（CH343/COM4）烧录成功；PSRAM 8MB、Flash 16MB、200 颗灯识别；探灯三颗按预期亮（红/绿/蓝）。补记烧录方法、板子接口与引脚位置 |
| V1.6 | 2026-12-14 | 新增**流水灯自检**模式（`WS2812_PROBE_FLOW_ENABLE`）：带尾迹光点跑完 200 颗、每圈换色（红→绿→蓝）；`ws2812_pack()` 拆出 `ws2812_pack_cap()` 供台架单独设亮度；新增 §6.6 |
| V1.7 | 2026-12-14 | **接上 MPU6050 并通过**：`WHO_AM_I = 0x74`（兼容片）、零偏标定成功（1 轮、0.19 dps / 0.0035 g）、运行时自动刷新生效；轴向因平放未测（78° 离竖直）。新增 §6.7 |
| V1.8 | 2026-12-14 | **轴向符号修正**：加速度计静止输出「向上」，`tilt=L̂·ĝ`；用户装法 +Y 朝剑尖（向下）→ `SWORD_AXIS_Y` 由 +1 改 **-1**。否则 `tilt=-1`、带符号门限永远不过 |
| V1.9 | 2026-12-14 | **轴向标定通过、商品模式生效**：`sword axis MEASURED (0.006,-0.996,0.086)`，mounting error 4.9°；重启直接 `factory calibration OK -- boot calibration skipped`；`tilt=+1.00` 确认符号修正 |
| V1.10 | 2026-12-15 | **姿态解算符号/命名理顺**（ESP32-S3 主线）：`blade`=柄→尖、`up`=加速度计静止方向（朝上）、`tilt=-dot(blade,up)`、`tipv=ω×blade`；`SWORD_AXIS_Y` 改回 **+1**；轴向 NVS magic `SWA1`→**`SWA2`**；重标成功 `(0.006,1.000,-0.028)`、1.6°，重启跳过标定；新增 §6.8 |
| V1.11 | 2026-12-19 | **TFT 圆屏台架**：1.28 寸 GC9A01（240×240，8 针；方形 PCB + 圆形屏）、SPI；新增 `bsp_tft` 驱动和两张 240×240 图；`TFT_DEMO_ENABLE=1` 独立 demo，3 秒轮播，不动 IMU/灯带/NVS；已烧录、串口通过，**用户接屏实测 OK**；另记录整包烧录清 NVS 的问题并恢复标定；新增 §6.9 / §6.10 |
| V1.12 | 2026-12-19 | **TFT 接进正常固件**：新增 `TFT_SLIDESHOW_ENABLE=1`，`tft_task` 优先级 2 与 IMU/LED 并行；`TFT_DEMO_ENABLE=0` 时正常固件启动前创建屏幕任务，独立测屏保留；正常固件启动同时确认 TFT、WS2812、MPU NVS 标定加载，`factory calibration OK -- boot calibration skipped`；新增 §6.11 |

---

## 1 迁移：为什么换主控

### 1.1 原来的方案

STM32F103C8T6 核心板，CubeMX + Keil MDK 5。已经跑通三招动作识别（刺 / 云 / 撩），
但存在两个实际问题：**阈值不准**，以及**看不到中间量**（USART1 被语音模块占用，只能靠 Keil Watch 盯变量）。

### 1.2 换 ESP32-S3 的直接原因

| 维度 | STM32F103C8T6 | ESP32-S3-N16R8 |
|---|---|---|
| 内核 | Cortex-M3 @ 72MHz | Xtensa LX7 双核 @ 240MHz |
| 片内 RAM | 20 KB | 512 KB |
| 片内 Flash | 64 KB | **0（靠外部 SPI Flash 启动）** |
| 模块内 Flash | — | 16 MB SPI NOR |
| 模块内 PSRAM | — | 8 MB 八线 |
| 编译工具 | Keil MDK（ARM 专用） | PlatformIO + ESP-IDF（Xtensa GCC） |
| 调试 | Keil Watch 窗口 | 串口日志，`%f` 直接打 |
| RTOS | 需要自己移植 | FreeRTOS 是地基，`app_main()` 本身就是任务 |
| 联网 | 无 | WiFi + BLE 5 |

**关键结论：Keil MDK 只支持 ARM 内核，ESP32-S3 是 Xtensa，物理上编不了。**
替代链是 PlatformIO + ESP-IDF 6.1 + xtensa-esp-elf-gcc 15.2.0，已在本机验证可用。

### 1.3 迁移带来的真实收益

1. **printf 回来了** —— 调试不再依赖调试器，中间量全部可打
2. **8MB PSRAM** —— F103 的 20KB 装不下动作数据录制（1000 条要 16KB），现在随便记
3. **16MB Flash** —— 字库、动画、动作库、音频都有地方放

---

## 2 硬件与存储架构

### 2.1 必须先澄清的三个层次

这一块最容易理解错，先说清楚：

| 层次 | 实际情况 |
|---|---|
| **ESP32-S3 芯片** | **片内 0 字节 Flash**。它靠外部 SPI Flash 启动，自身没有非易失存储 |
| **WROOM-1-N16R8 模组** | 封装内叠了两颗独立芯片：**16MB SPI NOR Flash** + **8MB 八线 PSRAM** |
| **外挂的 W25Q64 一类芯片** | 独立的一颗 **8MB** SPI NOR Flash，挂在 SPI2 上，当普通外设用 |

所以「ESP32-S3 自带的 Flash」这个说法本身需要拆开看：
真正「自带」的是**模组封装内的那颗 16MB**，不是芯片内部。

### 2.2 W25Q64 和模组内 Flash 的关系

**同类型，不是同一个东西。**

- 都是 SPI NOR Flash，读写协议同一套
- 模组内那颗走**专用 SPI0/SPI1 总线**，被 cache 直接映射，程序在那儿 XIP 执行
- 外挂的 W25Q64 只能走 **SPI2**，当普通外设访问，不能拿来做 XIP
- 容量不同：16MB vs 8MB

### 2.3 W25Q64 不是 EEPROM

这个区别决定了能不能直接拿它存标定值：

| 特性 | W25Q64（SPI NOR Flash） | 真 EEPROM（如 24C256） |
|---|---|---|
| 擦写单位 | **4 KB 扇区**（必须整块擦） | **单字节** |
| 寿命 | 约 **10 万次**/扇区 | 约 **100 万次**/字节 |
| 容量 | 8 MB | 32 KB |
| 写入流程 | 读-改-写整扇区 | 直接改一个字节 |

**结论：把频繁改写的标定值直接写 NOR Flash，会很快磨坏扇区。**
正确做法是走 **NVS** —— 它内部做了磨损均衡和掉电保护。

### 2.4 本项目要不要外挂 W25Q64

**当前不需要。** 分区表里 `storage` 有 **12.94 MB 空闲**，装字库、动作库、动画绰绰有余。

只有三种情况值得加：

1. 内容需要**可更换**（插拔、产线单独烧录）
2. 需要的容量超过 13 MB
3. 想做应用与内容的物理隔离

真加了也不影响上层：`bsp_storage` 的接口已经把后端抽象掉了，只换 asset 部分实现。

### 2.5 分区表

文件：`partitions.csv`（**必须是纯 ASCII**，见附录 C 第 3 条）

```
nvs       data  nvs     0x009000    24 KB   键值对：标定值、设置
phy_init  data  phy     0x00F000     4 KB   射频校准（IDF 用）
factory   app   factory 0x010000     3 MB   应用
storage   data  spiffs  0x310000  12.94 MB  字库 / 动画 / 动作库
```

合计正好用满 16 MB。应用起始 `0x10000`，合并 bin 的烧写偏移为 `0x0 / 0x8000 / 0x10000`。

---

## 3 软件架构

### 3.1 三层

| 层 | 目录 | 允许出现 | 禁止出现 | 换芯片时 |
|---|---|---|---|---|
| **平台层** | `src/main.c` | FreeRTOS、ESP_LOG、任务创建、核绑定 | — | 重写 |
| **BSP 层** | `src/bsp/` | ESP-IDF 外设 API（RMT / i2c_master / NVS / SPIFFS） | 业务逻辑 | 重写 |
| **APP 层** | `src/app/` | 纯 C、`math.h` | `esp_*` / `gpio` / `nvs_` / `freertos` / `ESP_LOG` | **一行不用改** |

审计结果：APP 层对上述符号 **0 命中**。
日志走 `bsp_log.h` 的 `BSP_LOGI`，时间走 `bsp_time.h`，硬件全部走 BSP。

### 3.2 FreeRTOS 任务

| 任务 | 核 | 优先级 | 周期 | 职责 |
|---|---|---|---|---|
| `imu_task` | 1 | 10 | 5 ms (200Hz) | 读 MPU6050 → 姿态解算 → 三招判定 → 推事件 |
| `led_task` | 1 | 5 | 16 ms (60fps) | 消费事件（光效 + 音效）→ 渲染 → RMT 发送 |
| `tft_task`（可选） | 1 | 2 | 每 3 秒切图 | 初始化 GC9A01，轮播两张图；不碰事件队列 |

IMU / LED 两个任务都钉在 core 1（APP_CPU），core 0 留给 WiFi/BT。
屏幕任务优先级 2、也在 core 1；它是可选的，不参与 `app_event` 队列。

**必须同核的原因**：`app_event` 是无锁单生产者单消费者环形缓冲，只靠 `volatile`。
同核时天然顺序执行；一旦跨核，Xtensa 可能乱序写，队列会坏。

> **TFT 运行模式**（2026-12-19）：`TFT_DEMO_ENABLE=0` + `TFT_SLIDESHOW_ENABLE=1`
> 是当前集成模式——正常固件照常跑，`tft_task` 与 IMU/LED 并行。独立测屏仍可用
> `TFT_DEMO_ENABLE=1`，此时 `main()` 只跑 `tft_task()`，不创建上述任务、不调用
> `app_init()`；独立测屏不读 IMU、不写 NVS 标定、不驱动灯带和音频。

### 3.3 和 ARM 版的关系

`app_imu.c` / `app_gesture.c` / `app_light.c` / `app_event.c` 初始是从
`ARM/Sword/Core/` 直接拷贝的。**2026-12-15 起 ESP32-S3 是唯一主线，ARM 版仅借鉴参考**，
不再要求逐字节一致：`app_imu.c` 与 `app_gesture.c` 已为符号/命名理顺独立修改
（`blade` / `up` 约定，见 §6.8）；`app_light.c` / `app_event.c` 目前仍与 ARM 相同。

---

## 4 标定方案

### 4.1 陀螺零偏：为什么每次上电都标定

#### 4.1.1 直觉上应该存起来，但前提不成立

「零偏是固定值，测一次存起来用一辈子」—— 这个前提对 MEMS 陀螺**不成立**：

| 影响因素 | 量级 |
|---|---|
| 出厂初始零偏 | 单个器件可到 ±20 dps |
| **温度漂移** | 每 °C 几个 0.0x dps，温度一变换几个 dps |
| 上电重复性 | 每次上电零位都会变一点 |
| 焊接应力 / 老化 | 缓慢变化 |

所以在 25°C 标定、存进 Flash，到 40°C 再读出来用，**旧值大概率比现场测的更差**。
PX4、Betaflight、ST 官方例程统一采用上电静止标定，就是这个原因。

#### 4.1.2 真正的缺陷不在「每次都测」，而在「测的时候板子在动」

原始实现的漏洞：不管采集窗口里板子在不在动，照单全收。
上电时正好把剑拿起来，1 秒窗口采到 100 dps 的运动，零偏被写成 +100，
之后三招**系统性全错，而且完全静默没有任何报错**。

这才是需要修的地方。

#### 4.1.3 三道判据

| 判据 | 门槛 | 抓什么 |
|---|---|---|
| 陀螺标准差 | 2.0 dps | 抖动、挥动、走路 |
| **加速度标准差** | **0.020 g** | **匀速转动**（陀螺方差抓不到，但重力方向在变） |
| 零偏幅值 | 100 dps | 离谱值兜底 |

**为什么光看陀螺方差不够**：标准差只能抓抖动，抓不到匀速转动。
慢慢把剑转一圈，窗口内陀螺读数很平滑（方差小）但均值很大，
会被误判成「静止」。而转动会改变重力方向，加速度向量变化剧烈 —— 必须加第二路。

**门槛是仿真扫出来的**（静止加速度噪声约 0.004 g）：

```
转速      0 dps -> acc sd 0.004 g  通过
手抖      3 dps -> acc sd 0.015 g  通过
轻微晃    8 dps -> acc sd 0.041 g  拒绝
明显转   15 dps -> acc sd 0.075 g  拒绝
```

最初拍的 0.05 g 太松（8 dps 都放行），按扫描结果改成 0.020 g。

#### 4.1.4 一个必须承认的理论盲区

剑**绕竖直轴（重力方向）匀速转动**时：重力方向不变（加速度纹丝不动），
陀螺只看到一根恒定角速度 —— 这在数学上和零偏**完全一样**，
任何单窗口算法都区分不了。

实际手持做不到 1 秒完美匀速（总有起停，就会产生方差），概率很低；
真踩到靠「零偏幅值 100 dps」兜底。这是方案原理上的极限，换写法也一样。

#### 4.1.5 失败时的降级链

```
测成功          -> 采用，同时存进 NVS                        -> FRESH
测失败 × 3 轮   -> 读 NVS 里的旧值（有温漂误差）             -> STORED
NVS 也没有      -> 置 0（等于不扣零偏），绝不留错误偏移      -> NONE
```

宁可不准也不要错：错误的偏移会让三招**系统性**全错，
零偏为 0 只是精度差一点（判定门限是 150~300 dps，几个 dps 是噪声）。

#### 4.1.6 灯语

| 灯 | 含义 |
|---|---|
| 红常亮 | 正在标定，别动 |
| **绿** | 标定成功（FRESH） |
| **黄** | 没测成，用了上次存的值（STORED） |
| **红闪 3 次** | 彻底失败（NONE） |
| 红常亮不灭 | MPU6050 没通，查接线 |

开关：`bsp_config.h` → `IMU_CALIB_LED_HINT`

### 4.2 加速度：为什么**不需要**零偏校准

#### 4.2.1 加速度确实在用，而且是最核心的一环

`app_imu.c` 里加速度参与：重力参考 `acc_lpf`、单位化 `up`、角速度分解的轴、
`tilt`、`acc_dyn`、剑尖速度的竖直/水平分解。**没有加速度这套算法一步都走不了。**

#### 4.2.2 但零偏对 `acc_dyn` 是精确抵消的

关键在 `acc_dyn = acc_g − acc_lpf` 是个**差值**，零偏在两边同时出现：

```
无零偏  : 峰值 acc_dyn_along_blade = 1.937500 g
40mg偏  : 峰值 acc_dyn_along_blade = 1.937500 g
差值    : 0.000e+00 g
```

不是「影响小」，是**数学上精确为零**。

#### 4.2.3 对 `tilt` 也只是二阶小量

```
无零偏  : 静止 tilt = 1.000000
40mg偏  : 静止 tilt = 0.999201
差值    : 0.000799
```

因为 `tilt` 用的是**单位化**的 `up`，零偏被开方稀释成二阶量。

#### 4.2.4 反过来做的危害

如果像老代码那样给加速度扣固定零偏，等价于**把重力参考系本身减掉**。
平时看不出问题（减的是常数），但只要零偏随温度漂移 10 mg，
`acc_dyn` 立刻多出 0.01 g 的假信号，而 `acc_lpf` 不再等于真实重力，`tilt` 直接崩。

**记录：SWD-0016。**

### 4.3 剑身轴向 blade：加速度真正需要校准的东西

#### 4.3.1 为什么它是大头

`SWORD_AXIS_*` 是编译期写死的 `(0,1,0)`，但 IMU 是手工焊在板上的，
对位误差轻松 5~10°。而 blade 偏 θ 会直接污染三个特征：

| blade 偏角 | tilt 误差 | 刺的投影损失 | 占 0.50 门限 |
|---|---|---|---|
| 0° | 0.000 | 0.000 g | — |
| 5° | 0.087 | 0.008 g | 17% |
| **10°** | **0.174** | 0.030 g | **34%** |
| 20° | 0.342 | 0.121 g | 68% |

**对照：** 同样 0.0008 的 tilt 误差，40 mg 的加速度零偏只需要 blade 歪 **0.1°** 就能造成。

**轴向误差比零偏误差敏感约 100 倍。**

#### 4.3.2 为什么必须竖直姿态

原理：剑身竖直（剑尖朝下）且静止时，加速度计的平均读数指向**天**；
把它取反就是剑身 `blade`（柄→尖）。符号约定见 §6.8。

自由度论证：

- `blade` 是三维单位向量 = **2 个自由度**
- 每种姿态只给出**一条**方程：`dot(blade, up) = cos(剑身与向上方向的夹角)`
- 平放 = 剑身⊥up（90°）→ 一条方程 → **还剩 1 个自由度**
- 竖直 = 剑身∥up（0° 或 180°）→ `dot(blade, up) = ±1` → **两个自由度一次确定**

#### 4.3.3 为什么「换朝向再多平放几次」没用

绕竖直轴转动时，重力在**传感器坐标系**里完全不变（转动轴与重力平行，该分量不受影响）。
仿真实测 8 个朝向，读数全部相同：

```
朝向  0° -> 重力在传感器系 [0, 0, -1]
朝向 30° -> 重力在传感器系 [0, 0, -1]
朝向 90° -> 重力在传感器系 [0, 0, -1]
朝向270° -> 重力在传感器系 [0, 0, -1]
8 个朝向拿到的重力向量完全相同吗？ True
```

平放解出来的是**一整个圆**的解，彼此差几十度，全部都满足约束：

```
(0, 1, 0)          与名义轴向夹角   0°   <- 真值
(0.707, 0.707, 0)                45°
(1, 0, 0)                        90°
(0, -1, 0)                      180°
```

被消掉的那个自由度是**偏航**：传感器相对剑身转了多少度，平放永远测不出来。

**记录：SWD-0023。**

#### 4.3.4 自动标定流程

```
1. 让剑身竖直、剑尖朝下且静止（挂绳子 / 夹住剑柄垂下 / 剑尖抵桌面手扶，都可以，不必非用绳子）
2. 上电 -> 红灯 -> 标定窗口内顺带测轴向
3. 判据：与编译期常数的【带符号】点积 > 0.90（约离竖直 26° 以内）
4. 测到的值（加速度方向取反得到 blade）存进 NVS，以后每次上电自动加载
```

**为什么用带符号点积**：只在「剑尖朝下」时测。倒着挂不触发，免得方向录反。
平放时 `dot ≈ 0`，**不会误测**。

日志会直接告诉你焊歪了多少度：

```
mpu6050: sword axis MEASURED: (0.0064, 0.9996, -0.0277)  [dot=1.000]
sword:   sword axis: MEASURED (0.006, 1.000, -0.028), mounting error 1.6 deg
```

没测成时会说人话（而不是吐一个看不懂的 dot 值）：

```
mpu6050: sword axis NOT measured: sword is 89 deg away from vertical
         (need < 26 deg, dot=0.021). Keep the blade vertical and still to calibrate it.
```

**⚠️ 这个门限有一个必须承认的副作用（鸡生蛋）**：判据里的参考量是**编译期常数**
`SWORD_AXIS_* = (0,1,0)`，不是「上一次测到的真实轴向」。所以：

| 装配误差 | 结果 |
|---|---|
| < 26° | 正常测到，写入 NVS，从此免校准 |
| **> 26°** | **永远测不到** —— 门限和被怀疑的那个量本身就是同一个东西，串口只会无限重复 `NOT measured` |

补救两条路：① 临时把 `SWORD_AXIS_AUTOCAL_MIN_DOT` 调松（牺牲「防止倒挂录反」的保护）；
② 产线工具直接按 §4.4 的格式写 NVS，跳过测量。

设计上本可以让判据改用「上一次存下的轴向」来自我修正，但那会让第一次标定仍然无解，
而且一旦录反了没有任何纠正手段 —— 权衡后选择保留编译期常数这个「不可辩驳的锚」。
产线上遇到反复标不上的板子，**先怀疑 IMU 焊偏超过 26°**，再怀疑固件。

#### 4.3.5 两套标定的姿态要求不同

| 标定 | 姿态 | 频率 |
|---|---|---|
| 陀螺**零偏** | 平放桌面最静（也可是竖直，只要不动） | 每次上电自动 |
| 剑身**轴向 blade** | **必须竖直** | **一次就够**，存 NVS，除非拆装 |

竖直一次可以同时完成两件事，所以「手动竖直校准」是可行的单一流程。

### 4.4 存了哪些标定数据、为什么这么存

**先说结论：能存的都存了。** 空间从来不是限制 —— 标定数据一共 44 字节，
而 NVS 分区有 24 KB、资产分区有 12.94 MB。

| 数据 | 存了吗 | 存在哪 | 当主用值还是兜底 |
|---|---|---|---|
| 陀螺零偏 | **已存** | NVS `gyrobias` | **兜底**（成功后才会被现场值覆盖） |
| 加速度零偏 | 没存 | — | **没有东西可存**（本来就不校准，见 §4.2） |
| 剑身轴向 blade | **已存** | NVS `swordaxis`（magic `SWA2`） | **主用值**，一次标定长期有效 |

数据量：

```
陀螺零偏记录  12 字节 + 版本头 8 = 20 字节
剑身轴向记录  16 字节 + 版本头 8 = 24 字节
```

#### 4.4.1 为什么陀螺零偏存了也只能当兜底

不是空间问题，是**物理问题**：MEMS 零偏随温度漂移，25°C 存的值到 40°C 就是错的。

但要注意：**在这个应用里几 dps 的漂移其实无所谓** —— 判定门限是 150~300 dps。
真正致命的只有一种情况：**标定时采到运动**，存下一个 100 dps 的假零偏。
这个已经用 §4.1.3 的三道判据挡住了。

所以策略是两头都要：

- 每次上电现场测（准，且能挡住污染）
- 测成就存下来（下次万一测不成有兜底）

#### 4.4.2 如果就是想让存的值当主用

已经留了开关，`bsp_config.h`：

```c
#define IMU_CALIB_POLICY   IMU_CALIB_POLICY_STORED_FIRST
```

上电直接读 NVS，省掉 1 秒标定。代价是温漂不补偿。
适合"急着看效果、且环境温度变化不大"的场合。

#### 4.4.3 启动计数器：解决「存的值有多旧」

存下来的数据不知道是什么时候测的，凭什么信它？所以加了一个 NVS 累加计数器，
每条标定记录带上「标定于第几次上电」：

```
storage: nvs ready (namespace "sword"), this is boot #12
mpu6050: bias loaded from NVS: -12 / 7 / 3
         (recorded at boot #9, now #12, 3 boot(s) ago, 31.0 C)
```

一眼看出兜底值的新鲜度。隔了几十次启动的记录，可信度自然要打折。

计数器每次上电写一次 NVS —— 相对 10 万次寿命可以忽略。

#### 4.4.4 一个附带的好处：结构体改版是安全的

这次给零偏记录加 `boot_count` 字段，记录尺寸从 12 变 16 字节。
按老办法，Flash 里的旧数据会被当成新结构体解析，得到垃圾零偏，**而且不报错**。

由于用了 `bsp_storage_kv_*_versioned`（magic + 长度双校验），
旧记录直接判为 `BAD_DATA` 当作不存在，走默认值。

同时把 magic 从 `'GYB1'` 换成 `'GYB2'`，语义上更明确：**格式变了，旧数据作废**。
不用手动擦 Flash。

### 4.5 商品化：玩家开机零操作

> 原始需求：**"我这个剑未来是要作为商品售卖的，总不可能每一次玩家用户拿到了，
> 开机还要自己傻乎乎的做一遍校准吧？他们还有可能做不对。"**

这一条把设计前提从「开发者调试」改成了「面向不认识这套东西的玩家」。

#### 4.5.1 校准归属重新划分

| 校准项 | 本质 | 谁做 | 频率 |
|---|---|---|---|
| **剑身轴向 blade** | **机械安装量** —— 芯片焊上去就固定了 | **工厂产线** | 每台一次，永久 |
| **陀螺零偏** | 电学量，随温度漂移 | 工厂一次 + **运行时悄悄跟踪** | 持续微调 |

玩家一次都不做。

**为什么不能让玩家做**：让用户把剑竖直举 1 秒，会有人晃、会有人倒着举、
会有人在挥动中开机 —— 而且出问题时玩家不知道发生了什么，只觉得「这剑不好用」。

#### 4.5.2 运行时零偏自动跟踪（关键机制）

剑大部分时间是**静止**的（插在架子上、放桌上、挂墙上）。
只要检测到连续静止，就用这段时间的均值刷新零偏，**玩家完全无感**。

判据：**瞬时偏离**，而不是方差。

```
每一拍：| gyro[i] − bias[i] | > 1.5 dps  -> 认为在动，计数清零
连续 400 拍（2 秒 @200Hz）都在阈值内     -> 用这 400 拍的均值整段替换零偏
```

**为什么这个判据比开机标定更可靠**：

| | 开机标定 | 运行时跟踪 |
|---|---|---|
| 判据 | 窗口内**方差** | 单拍**瞬时偏离** |
| 匀速转动 | ❌ 方差很小，抓不到（已知盲区 §4.1.4） | ✅ 读数≠0，偏离必超阈值 |
| 采样时长 | 1 秒 | 2 秒 |
| 玩家参与 | 需要保持静止 | 无 |

**整段替换而不是增量微调**：400 拍的均值噪声已经很小，直接替换比慢速 IIR
收敛快、也不会有累积误差。

**不写 NVS**：运行时刷新只在内存里生效，掉电回到工厂值。
下次上电后只要静止 2 秒又会重新收敛，零额外 Flash 磨损。

#### 4.5.3 开机流程对比

| | 开发者模式（V1.1 及以前） | **商品模式（V1.2）** |
|---|---|---|
| 已标定的机器 | 红灯 1 秒标定 → 绿 → 待机 | **绿灯 150ms → 直接待机** |
| 未标定的机器 | 红灯标定 → 绿/黄/红闪 | 同左（这就是工厂标定流程） |
| 玩家操作 | 要摆姿势 | **零** |
| 做错的可能 | 有 | **消除** |

判断依据：`bsp_mpu6050_calibration_complete()` ——
真去 NVS 读一遍并校验 magic，零偏和轴向都有效才算「已标定」。

#### 4.5.4 工厂产线流程

```
1. 新板第一次上电
   -> 检测到未标定 -> 红灯（标定中）
2. 把剑夹/挂成竖直，保持静止 2~3 秒
3. 绿灯 -> 零偏 + 剑身轴向都已写入 NVS
4. 断电，装箱
```

之后玩家拿到手，开机就是绿灯 150ms → 待机，**不需要做任何事**。

日志会明确记录：

```
storage: nvs ready, this is boot #1
mpu6050: calibrated OK: bias = -12 / 7 / 3 LSB (gyro noise 0.18 dps, ...)
mpu6050: sword axis MEASURED: (0.0087, 0.9999, -0.0125)  [dot=0.999]
sword:   gyro bias: FRESH (measured this boot, 1 attempt(s))
```

第二次上电（玩家手上）：

```
storage: nvs ready, this is boot #2
sword:   factory calibration OK -- boot calibration skipped (the player does nothing)
```

#### 4.5.5 配置开关

`bsp_config.h`：

```c
#define IMU_FACTORY_CALIB_SKIP_BOOT     1   /* 1 = 已标定则跳过开机标定（商品模式）*/
#define IMU_BIAS_AUTOZERO_ENABLE        1   /* 1 = 运行时零偏自动跟踪 */
#define IMU_BIAS_AUTOZERO_STILL_DPS     1.5f
#define IMU_BIAS_AUTOZERO_SAMPLES       400
```

调试阶段可以关掉 `SKIP_BOOT`，每次都重新标定（两个分支都验证过能编译）。

#### 4.5.6 还没做、但商品化需要的

| 项目 | 说明 |
|---|---|
| 工厂产线工具 | 当前靠串口日志人工判断。量产需要一个上位机：显示状态、记录序列号、写产测标记 |
| 标定结果校验 | 记录标定的 noise / dot，超范围判不合格（当前只打印，不拦截） |
| 还原出厂设置 | 玩家误操作后的一键恢复（当前需 `bsp_mpu6050_bias_erase()` + `axis_erase()`） |
| 断电续标 | 工厂标定只做了一半就断电 —— 下次上电会重新进入标定，行为正确但没提示 |

---

## 5 非易失存储接口（EEPROM 预留）

### 5.1 为什么需要这一层

ESP32-S3 **没有片内 EEPROM**。STM32 上那种 `EEPROM_Read/Program` 的用法这里不存在。
16MB 片外 Flash 被切成两条路用，统一收口成一套接口。

### 5.2 两条路

| 用途 | 后端 | 分区 | 容量 | 特点 |
|---|---|---|---|---|
| 标定值、设置项 | **NVS** | `nvs` | 24 KB | 小、频繁改写、要原子性、有磨损均衡 |
| 字库、动作库、动画帧、音效 | **SPIFFS** | `storage` | 12.94 MB | 大、按文件读写 |

把标定值塞 SPIFFS 又慢又浪费；把几百 KB 字库塞 NVS 会碎片化。所以分开。

### 5.3 接口

文件：`include/bsp/bsp_storage.h`

```c
/* 初始化：挂 NVS + SPIFFS。资产分区不可用也算成功 */
uint8_t bsp_storage_init(void);

/* 小数据（原始） */
uint8_t bsp_storage_kv_set(const char *key, const void *data, size_t len);
uint8_t bsp_storage_kv_get(const char *key, void *out, size_t expected_len);
uint8_t bsp_storage_kv_erase(const char *key);
uint8_t bsp_storage_kv_exists(const char *key);

/* 小数据（带 magic 版本校验 —— 推荐用法） */
uint8_t bsp_storage_kv_set_versioned(const char *key, uint32_t magic,
                                     const void *data, size_t len);
uint8_t bsp_storage_kv_get_versioned(const char *key, uint32_t magic,
                                     void *out, size_t expected_len);

/* 大文件：字库 / 动画 / 动作库，name 支持 "font/xxx.bin" */
uint8_t bsp_storage_asset_write(const char *name, const void *data, size_t len);
uint8_t bsp_storage_asset_read(const char *name, void *out, size_t max_len,
                               size_t *out_len);
uint8_t bsp_storage_asset_size(const char *name, size_t *out_size);
uint8_t bsp_storage_asset_exists(const char *name);
uint8_t bsp_storage_asset_erase(const char *name);

/* 容量统计 */
void bsp_storage_get_info(bsp_storage_info_t *out);
```

返回码：`OK / ERR / NOT_FOUND / NO_PARTITION / TOO_LARGE / BAD_DATA / BAD_NAME`

### 5.4 为什么要有 `_versioned` 这一对

以后结构体加字段，Flash 里还躺着旧数据。直接按新结构体解析会得到垃圾值，
**而且不报错** —— 最难查的那种 bug。

`_versioned` 在数据头上加 4 字节 magic + 4 字节长度，对不上就当没有、走默认值。
**改结构体时把 magic 换一个数，旧数据自动失效，不用手动擦 Flash。**

### 5.5 后端替换指南

接口语义（返回码、magic 校验、版本化）保持不变即可换后端：

| 目标器件 | 需要改什么 | 说明 |
|---|---|---|
| 保持现状 | 不用改 | NVS + SPIFFS |
| 外挂 W25Q64 | 换 asset 部分实现 | 挂 LittleFS 或 FAT，KV 仍留 NVS |
| 真 EEPROM（24C256） | 换 KV 部分实现 | 字节级写、100 万次寿命；容量小，只放标定值 |

判据很简单：能装下并且掉电不丢，就能当后端。

### 5.6 当前状态

| 项目 | 状态 |
|---|---|
| KV（陀螺零偏、剑身轴向） | 已实现并在用 |
| 资产读写 API | 已实现 |
| 字库 / 动画 / 动作库的实际数据 | 为空，等素材和 PCB，调用 `bsp_storage_asset_write()` 写入 |

---

## 6 验证数据

### 6.1 构建

```
SUCCESS  零 warning
当前：正常固件 + TFT 轮播（TFT_DEMO_ENABLE=0, TFT_SLIDESHOW_ENABLE=1）
  Flash 17.8% (559941 / 3145728 bytes)   RAM 6.0% (19692 / 327680 bytes)
  运行时另分配 115200 B 内部 DMA 帧缓冲
独立测屏（TFT_DEMO_ENABLE=1）     Flash 14.7% (462853)   RAM 5.3% (17260)
关屏正常固件（两个 TFT 宏都 0）   Flash 9.2% (290781)    RAM 5.9% (19280)
```

> 探灯版比正常固件小：`app_init` 停在原地之后，后半段初始化被编译器当作不可达代码裁掉了。
> 三种构建都是 2026-12-19 的结果；12-15 的合并 bin 356,752 字节在
> `_backup\Sword\20261219-173049\bin\`。
> 当前板子运行集成模式；独立 demo 和关屏模式仍保留为编译开关。

### 6.2 分区表（解析 partitions.bin 逐条核对）

```
nvs        data  0x009000  0x006000
phy_init   data  0x00F000  0x001000
factory    app   0x010000  0x300000
storage    data  0x310000  0xCF0000
用到 0x1000000 = 16.00 MB（正好用满）
```

### 6.3 架构审计

| 检查项 | 结果 |
|---|---|
| APP 层硬件/平台符号（`esp_` `gpio_` `rmt_` `i2c_` `HAL_` `nvs_` `freertos/` `ESP_LOG` `spiffs`） | **0 命中** |
| 与 ARM 的关系 | `app_imu.c` / `app_gesture.c` 已独立改（2026-12-15 符号/命名）；`app_light.c` / `app_event.c` 仍逐字节相同；ESP32-S3 为主线，不要求同步 |
| 源码规模 | 25 个手写 `.c/.h` / 4,851 行；另有生成的 `tft_images.c` 14,416 行 / 230,400 B 图片数据 |
| 函数总数（源码定义扫描，含 static） | 101 |

### 6.4 仿真数据出处

本稿第 4 章的数值来自三个 Python 验证脚本，逻辑与 C 实现一致：

1. 加速度零偏抵消（`acc_dyn` 差值为 0，`tilt` 差 0.0008）
2. 轴向误差影响（5°/10°/20° 对应 tilt 误差 0.087 / 0.174 / 0.342）
3. 平放无法解算轴向（8 个朝向重力向量全同，解集是一个圆）

### 6.5 首板台架验证：只点三颗（2026-12-14）

板子（成品最小系统开发板）和灯带（**200 颗/米**，5V）12-14 到货。
卖家不给原理图、不给资料、也不给「下载器」。200 颗全亮对第一次上电是**绝对不能做**的（12A），
所以先做一个只点三颗的台架模式：

| 项 | 内容 |
|---|---|
| 开关 | `bsp_config.h → WS2812_PROBE3_ENABLE 1` |
| 点亮 | **LED0 = 红、LED99 = 绿（中间）、LED199 = 蓝**，其余全灭 |
| 之后 | 固件停在原地（`app_init` 里 `for(;;)`）：不读 IMU、不标定、不跑灯效 |
| 目的 | ① 数据通不通 ② 颗数对不对 ③ 数据方向对不对（**红应该在数据输入端那头**） |

为什么要三种颜色而不是全亮白：**同色看不出首尾**，而首尾方向正是要测的东西。

实现改动（都很小）：

- `bsp_config.h`：`WS2812_LED_NUM` 1 → **200**、`WS2812_MAX_BRIGHTNESS` 255 → **35**（硬件共识定的上限）、
  新增 `WS2812_PROBE3_ENABLE`
- `bsp_ws2812.c`：把 `commit()` 里的发送段拆成 `ws2812_tx()`，新增 `bsp_ws2812_probe_three()`
  （直接写物理下标，**绕开**「位置→灯珠」的映射 —— 探灯就是要看物理灯）
- `app_sword.c`：`app_init` 在灯带初始化之后按 `WS2812_PROBE3_ENABLE` 分支；测试分支停在原地

测试一次要看的读法：

| 现象 | 说明 |
|---|---|
| 三颗都亮 | ✅ 数据链路通 |
| 只有红亮 | GPIO 对了，但后面断了 / 颗数不是 200（蓝应落在最后一颗） |
| 一颗都不亮 | 先怀疑数据线方向、共地、3.3V 直驱 5V 灯带（VIH 需 ≥3.5V，短距离常能凑合） |
| 红在「数据输出」那头 | 首尾接反 —— 改接灯带的 DI 端 |
| 蓝出现在第 N 颗 | 这颗就是灯带实际最后一颗 → 把 `WS2812_LED_NUM` 改成 N+1 |

**状态（2026-12-14 21:10 更新）：已上板，验证通过。**

板子到手后确认了这些事实（下次接手不用再猜）：

| 项 | 结果 |
|---|---|
| 板子接口 | 两个 Type-C：**COM**（CH343 转 UART0）和 **USB**（原生 USB，GPIO19/20） |
| 插 USB 口 | 枚举成 `303A:4001`，跑的是厂家 **TinyUSB demo**（串口里刷 `example: log -> USB`）—— **不是下载模式**，esptool 连不上 |
| 插 COM 口 | 枚举成 **CH343**（`1A86:55D3`，COM4）—— Windows **免驱**，esptool 直接能连、能烧 |
| 烧录命令 | `esptool --chip esp32s3 --port COM4 --baud 460800 write-flash 0x0 bin\sword_s3_firmware_16MB.bin`（338480 字节，哈希校验通过） |
| 芯片 | ESP32-S3 v0.2，MAC `1c:e4:cb:dd:25:a0`；Flash 16MB（Boya），DIO 80MHz |
| 启动日志 | `octal_psram: Found 8MB PSRAM device`、`flash io: dio`、`ws2812: init ok: 200 LED(s) on GPIO48`、`probe3: LED0=RED, LED99=GREEN, LED199=BLUE` |
| 引脚位置 | **GPIO48 在 47 和 45 之间**（靠近两个 Type-C 口那一排；另一排没有 48，所以一开始找不到） |
| 板载灯 | 有一个标 **RGB** 的白色方形灯珠，和 48 可能同线（探灯时可能一起亮红） |
| 板载按键 | `RST`、`BOOT` 两个按键丝印可见 |

**肉眼结果：三颗按预期亮（红/绿/蓝）。** 这同时确认了：RMT 时序对、GPIO48 对、
数据方向对（红在数据输入端那头）、灯带确实是 **200 颗**。

> 剩余未验证：整条 200 颗逐颗自检（有没有死灯）、MPU6050 与手势、电量/开关等。

### 6.6 流水灯自检（2026-12-14 晚，用户要求「玩一下」）

有了探灯结论之后，用户要一条**流水灯自检**：光点跑过整条 200 颗，逐颗确认有没有死灯，
同时看着玩。于是加了第二种台架模式（与探灯互斥）：

| 项 | 内容 |
|---|---|
| 开关 | `bsp_config.h → WS2812_PROBE_FLOW_ENABLE 1`（`WS2812_PROBE3_ENABLE` 置 0） |
| 光点 | 从 LED 0 走到 LED 199，带 **6 颗渐变尾迹**（255→127→63→31→15→7） |
| 速度 | `WS2812_PROBE_FLOW_STEP_MS = 20` ms/步（另有约 6ms 帧传输，一圈约 5 秒） |
| 颜色 | 每跑完一圈换一种：**红 → 绿 → 蓝**，三圈 ≈ 15 秒把每颗灯的 R/G/B 三个通道都点一遍 |
| 亮度 | 流水灯用 `WS2812_PROBE_FLOW_BRIGHTNESS = 200`；同一时刻最多亮 6 颗，≈0.12A（18650 供电富裕） |
| 之后 | 同样停在 `app_init` 的 `for(;;)`，不读 IMU、不标定、不跑灯效 |

实现：`bsp_ws2812.c` 里 `ws2812_pack()` 拆出 `ws2812_pack_cap(cap)`（正常路径仍用
`WS2812_MAX_BRIGHTNESS=35`）；新增 `bsp_ws2812_probe_flow_step(step)`，直接写物理灯缓冲；
`app_sword.c` 加 `#elif WS2812_PROBE_FLOW_ENABLE` 分支，20ms 一步循环。

启动日志已确认进入该模式：

```
ws2812: init ok: 200 LED(s) on GPIO48, T0H=400ns T1H=800ns
sword: PROBE FLOW mode: flowing-light self-test on 200 LEDs (tail 6, 20 ms/step, red->green->blue)
```

---

## 6.7 接上 MPU6050：第一次跑「正常固件」（2026-12-14 21:25）

> 本节保留 2026-12-14 的原始日志，当时符号约定是 `SWORD_AXIS_Y=-1`、`L̂` 为反剑尖方向。
> 2026-12-15 已按 V1.10 重构为 `blade`/`up`、`SWORD_AXIS_Y=+1`、NVS `SWA2`，当前有效日志见 §6.8。

两个 PROBE 宏都归 0，烧的是正常固件。MPU6050 用的就是 F103 时期那块老模块：

```
模块 VCC → 3V3     GND → GND     SDA → GPIO4     SCL → GPIO5     AD0 → GND（地址 0x68）
```

启动日志（关键行）：

```
I (7182) mpu6050: WHO_AM_I = 0x74
W (7338) mpu6050: calibration window 1/3 -- KEEP THE BOARD STILL for 1000 ms ...
I (8339) mpu6050: calibrated OK: bias = -24 / 21 / 24 LSB
         (gyro noise 0.19 dps, acc noise 0.0035 g, 200 samples, 35.9 C)
I (8341) mpu6050: sword axis NOT measured: sword is 78 deg away from vertical
         (need < 26 deg, dot=0.213)
I (8352) sword: gyro bias: FRESH  (measured this boot, 1 attempt(s))
I (8755) sword: sword axis: compile-time (0.0, 1.0, 0.0) -- hang the sword vertically
         during calibration to measure it
I (8771) main: tasks started on core 1 (imu 200Hz, led 62Hz)
I (9258) main: tilt=+0.21 T=0.00 C=0.00 L=0.00 | peak 0.00/0.00/0.00 | fire=0
I (10766) mpu6050: bias auto-refreshed while idle: -20 / 23 / 25 (update #1)
```

从这一屏能读出的东西：

| 现象 | 说明 |
|---|---|
| `WHO_AM_I = 0x74` | ✅ 就是 F103 那块**兼容片**，固件按设计接受（不是 0x00/0xFF 即通） |
| 1 秒窗口采到 **200 个样本** | ✅ 200Hz 采样跑满（I2C 400k 撑得住） |
| 陀螺噪声 0.19 dps、加速度噪声 0.0035 g | ✅ 都在门限内（2.0 / 0.020） |
| 零偏 -24 / 21 / 24 LSB，1 轮通过 | ✅ 标定成功并写入 NVS |
| 轴向 **未测**：离竖直 78°（dot 0.213） | 模块平放，正常；**下一步要竖直标定** |
| `bias auto-refreshed while idle` | ✅ 运行时自动跟踪生效（平放静止 2 秒后刷新） |
| `tilt = +0.21` | 与 78° 的倾斜一致（+Y 朝下时 tilt→+1） |

**下一步（轴向标定）**：把模块的 **+Y 轴朝下**竖直拿着、别动，按一下 RST；
1 秒窗口过后日志应出现 `sword axis MEASURED (...)` 和
`sword axis: MEASURED (...), mounting error ... deg`。之后断电重启应看到
`factory calibration OK -- boot calibration skipped`。

**轴向符号的一次修正（2026-12-14 晚）**：用户按「+Y 朝下」竖直拿着，串口 `tilt=-1.00`。
第一反应写成"拿反了"，用户反问"有没有可能现在才是 +Y 朝下" —— 对，他是对的。

原因是 MPU6050 静止时**加速度计输出的是「向上」**（+1g 指天），而 `tilt = L̂ · ĝ`。
要让「剑尖朝下（+Y 向下）时 tilt = +1」，L̂ 必须取 **(0, -1, 0)**。
原来的 `SWORD_AXIS_Y = +1` 等价于要求"+Y 朝上"才算剑尖朝下，
于是 `dot = +Y·ĝ = -1 < 0.90`，带符号门限永远不过、轴向永远测不到（串口只报 180° 离竖直）。

`bsp_config.h` 已改：`SWORD_AXIS_Y = -1.0f`，并重烧了固件。**用户不用翻装**。
教训：`tilt` 的符号依赖安装方向，靠"应该 +1"口号不可靠 ——
判方向要看 `dot = SWORD_AXIS · ĝ` 的**实测值**，并记住加速度计静止时输出向上。

**轴向标定通过（21:35 日志）**

```
I (7184) mpu6050: WHO_AM_I = 0x74
I (7334) mpu6050: sword axis loaded from NVS: (0.006, -0.996, 0.086)
I (7336) mpu6050: bias loaded from NVS: -13 / 22 / 20  (recorded at boot #1, now #2, 1 boot(s) ago, 35.0 C)
I (7339) sword: factory calibration OK -- boot calibration skipped (the player does nothing)
I (7503) sword: sword axis: MEASURED (0.006, -0.996, 0.086), mounting error 4.9 deg
I (7996) main: tilt=+1.00 T=0.00 C=0.00 L=0.00 | peak 0.00/0.00/0.00 | fire=0
```

| 看到 | 说明 |
|---|---|
| 轴向 `(0.006, -0.996, 0.086)` ≈ **-Y** | 与「+Y 朝剑尖」的装法一致，安装误差 **4.9°**（旧零偏 -13/22/20 是 boot #1 存的，35.0°C） |
| `factory calibration OK -- boot calibration skipped` | ✅ **商品模式（玩家零操作）第一次真机跑通**：零偏和轴向都在 NVS 里，上电直接可用 |
| `tilt = +1.00` | ✅ 符号修正生效：剑尖朝下 = +1 |

---

## 6.8 姿态解算符号理顺 + 重新标定（2026-12-15）

用户明确“ESP32-S3 是唯一主线、ARM 版只是借鉴参考”后，先做了一次只改符号/命名的重构：

| 项 | 旧（2026-12-14） | 新（2026-12-15） |
|---|---|---|
| 加速度计低通 | `grav` | `acc_lpf`（静止时指向天） |
| 单位化参考 | `ghat`（实际朝上，注释写反） | `up`（真实向上） |
| 剑身轴 | `L̂`（因 `SWORD_AXIS_Y=-1` 实际反剑尖） | `blade`（柄→尖），`SWORD_AXIS_Y=+1` |
| tilt | `dot(L̂, ghat)` | `-dot(blade, up)`（+1 剑尖朝下） |
| tipv | `ω×L̂`（实际反向） | `ω×blade`（真实剑尖转动方向） |
| 刺的投影 | `acc_dyn·Lhat`（方向反，取绝对值） | `acc_dyn·blade`（+ 为向尖） |
| 轴向 NVS | `SWA1` | **`SWA2`**（旧记录自动失效） |

等价性：`tilt`、`tipv` 的竖直/水平、`|acc_dyn·blade|` 与旧实现等价（撩和刺的判定量不变）；
云的 `dir` 现在按真实 `up` 的旋转方向定义，相比旧固件左右可能翻一下。

编译：SUCCESS 12.12 s，零 warning；Flash 9.2% (290785 / 3145728)、RAM 5.9% (19280 / 327680)；
源码 23 文件 / 4260 行；`app_imu.c`、`app_gesture.c` 已不再与 ARM 逐字节相同，
`app_light.c`、`app_event.c` 仍相同。2026-12-15 起 ESP32-S3 为唯一主线（ARM 仅参考）。

重新标定（MPU 竖直、+Y 朝下、静止 1 秒窗口）：

```text
W (7339) mpu6050: calibration window 1/3 -- KEEP THE BOARD STILL for 1000 ms ...
I (8340) mpu6050: calibrated OK: bias = -20 / 23 / 22 LSB
         (gyro noise 1.09 dps, acc noise 0.0040 g, 200 samples, 39.1 C)
I (8342) mpu6050: sword axis MEASURED: (0.0064, 0.9996, -0.0277)  [dot=1.000]
I (8348) sword: gyro bias: FRESH  (measured this boot, 1 attempt(s))
I (8759) sword: sword axis: MEASURED (0.006, 1.000, -0.028), mounting error 1.6 deg
I (8765) sword: init done, 8462 ms
I (9252) main: tilt=+1.00 T=0.00 C=0.00 L=0.00 | peak 0.00/0.00/0.00 | fire=0
```

重启验证（boot #2，没有触发标定）：

```text
I (368) storage: nvs ready (namespace "sword"), this is boot #2
I (7334) mpu6050: sword axis loaded from NVS: (0.006, 1.000, -0.028)
I (7336) mpu6050: bias loaded from NVS: -20 / 23 / 22  (recorded at boot #1, now #2, 1 boot(s) ago, 39.0 C)
I (7339) sword: factory calibration OK -- boot calibration skipped (the player does nothing)
I (7503) sword: sword axis: MEASURED (0.006, 1.000, -0.028), mounting error 1.6 deg
I (7996) main: tilt=+1.00 T=0.00 C=0.00 L=0.00 | peak 0.00/0.00/0.00 | fire=0
```

原始日志保存在 `D:\My_Project\_backup\Sword\20261215-220752\boot-calib-2026-12-15.log`、
`boot-skip-2026-12-15.log`。
结论：`blade`/`up` 约定生效，`SWA2` 记录加载正常，tilt=+1.00，重启商品模式跳过标定通过。

---

## 6.9 TFT 圆屏台架（2026-12-19，GC9A01）

> 本节记录台架阶段；之后屏幕已集成进正常固件，当前实现和构建数据见 §6.11。

用户到货一块 **1.28 寸圆屏**，资料里同时混着 1.54 寸 ST7789V 的图纸；
实物确认是 **GC9A01、240×240、SPI、8 针排针**。
注意：**蓝色 PCB 是方形，屏幕本身是圆形**（不是方屏），8 针顺序按丝印
`GND VCC SCL SDA RES DC CS BLK`。没有数据手册。

### 接线（GPIO7~12 已定稿到 P4 原理图 J401；机械位置待定）

| 屏幕排针 | 接到 | 说明 |
|---|---|---|
| VCC | 3.3V | 模组标称 3~5V，台架用 3.3V |
| GND | GND | 共地 |
| SCL | GPIO12 | SPI 时钟 |
| SDA | GPIO11 | SPI MOSI（**不是 I2C**） |
| RES | GPIO8 | 复位 |
| CS / DC | GPIO10 / GPIO9 | 片选 / 数据命令 |
| BLK | GPIO7 | 背光，GPIO 高电平亮 |

屏的 `SDA`/`SCL` 与 MPU6050 的 I2C 只是同名，不是同一条总线；
不要接到 GPIO4/5。GPIO7~12 只在台架测试时被屏幕占用。

### 软件实现

- 新增 `include/bsp/bsp_tft.h`、`src/bsp/bsp_tft.c`：
  - 只用 ESP-IDF 内置 `esp_lcd` 的 SPI panel IO，不引入额外组件；
  - GC9A01 初始化序列取自 Espressif `esp_lcd_gc9a01` v2.0.4 的默认初始化表；
  - 控制模式：SPI mode 0、40 MHz、RGB565、`MADCTL=0x48`（BGR + X 镜像）、`INVON`；
  - 全屏 240×240×2 = **115,200 字节**一次写入；先把图片从 Flash memcpy 到
    内部 115,200 字节 DMA 帧缓冲，再发 SPI；
  - `bsp_tft_init()` 清黑屏后开背光；`bsp_tft_show_image()` 等 DMA 完成再返回。
- 新增 `src/bsp/tft_images.c`：两张 240×240 RGB565（高字节在前）常量数组，每张
  115,200 字节；`src/bsp/tft_images.c` 是自动生成的数据文件。
- `src/main.c`：台架阶段 `TFT_DEMO_ENABLE=1` 时只跑屏幕轮播；后来并入
  `tft_task()` 供正常固件复用，见 §6.11。
- 图片来自桌面 `1052.jpg_wh860.jpg`、`1057.jpg_wh860.jpg`：各居中裁 573×573、
  缩到 240×240；保留原图中央水印。裁切预览在 `docs/tft_crop_01_240.png` /
  `docs/tft_crop_02_240.png`。
- 调试旋钮在 `bsp_config.h` TFT 段：`TFT_MADCTL`、`TFT_INVERT_COLORS`、
  `TFT_SPI_HZ`（40 MHz，线长导致不稳可降 20 MHz）。

### 构建数据

台架阶段两种模式都编译通过、零编译 warning：

| 模式 | Flash | RAM（静态） | 备注 |
|---|---|---|---|
| 正常固件 `TFT_DEMO_ENABLE=0` | 9.2% (290,781 / 3,145,728) | 5.9% (19,280 / 327,680) | 应用分区 3 MB |
| TFT demo `TFT_DEMO_ENABLE=1`（当时） | 14.7% (462,765 / 3,145,728) | 5.3% (17,260 / 327,680) | 运行时另分配 115,200 B DMA 缓冲；图片已编进 Flash |

当时台架合并 bin：**528,720 字节**，
SHA256 `0FBB77D90020CDDE914091A1A13DB325E50F96E835A396545DC2588AE9A22073`。
源码（不含生成的 `tft_images.c`）25 个 `.c/.h` / 4,851 行；另 `tft_images.c`
14,416 行 / 230,400 B 图片数据；函数 101 个（源码定义扫描，含 static）。

> **构建坑**：PlatformIO + ESP-IDF 6.1 下，主组件用 `EMBED_FILES` 生成 `.S` 时，
> SCons 报找不到生成的源文件（`embedded_files.json` 为空）。改成生成 C 数组的
> `tft_images.c` 后构建通过，记入 `SWD-0032`。

### 当前状态

**已烧录、串口通过（2026-12-19；最终 17:56 app-only）**：COM4 上线后先写了一次合并 bin
（528,720 B，哈希校验通过），但那次从 0x0 整包烧录也覆盖了 NVS（见 §6.10）；
恢复标定后改用 `write-flash 0x10000`，只烧 app。
复位日志确认：

```text
I (662) tft: GC9A01 240x240 ready: SCLK=12 MOSI=11 CS=10 DC=9 RST=8 BLK=7, SPI=40 MHz, MADCTL=0x48
I (662) main: TFT demo: 2 image(s), 3000 ms per image (IMU / LEDs / audio are skipped)
I (699) main: TFT demo: image 1/2
I (3730) main: TFT demo: image 2/2
```

**用户接屏上电实测 OK（2026-12-19 18:09）**：两张图轮播显示正常，TFT 台架验证完成。
台架阶段结束后，用户选择了把屏幕接进正常固件，见 §6.11。
启动日志：`D:\My_Project\_backup\Sword\20261219-173049\tft-demo-boot-2026-12-19.log`
（首次）、`tft-demo-final-2026-12-19.log`（最终 app-only）。

---

## 6.10 从 0x0 烧合并 bin 会清空 NVS（2026-12-19）

**现象**：第一次烧 TFT demo 时直接用 esptool 把合并 bin
（`bin\sword_s3_firmware_16MB.bin`, 528,720 B）写到 0x0。之后读 0x9000 的 24KB NVS：

```text
NVS_ALL_FF=True LEN=24576
```

12-15 标定的零偏 `-20/23/22` 和轴向 `(0.0064,0.9996,-0.0277)` 被清掉。
检查合并 bin 本身，`0x9000~0xF000` 也是连续的 `0xFF`。

**原因**：合并 bin 的布局是 bootloader@0x0、分区表@0x8000、app@0x10000，
**中间的空白被 `merge-bin` 填成 0xFF**；NVS 分区恰好位于 0x9000~0xF000 的空白里，
从 0x0 写整个文件等于把 NVS 一起擦掉。分区表是：

```text
nvs       0x009000  0x006000   (24 KB)   <- 被整包烧录覆盖
phy_init  0x00F000  0x001000   (4 KB)
factory   0x010000  0x300000   (3 MB)
storage   0x310000  0xCF0000   (~13 MB)
```

**修复/恢复**：

1. 本次恢复依据 12-15 日志，把两条记录重建进 NVS：
   - `gyrobias`：`-20 / 23 / 22 LSB`，温度 39°C，200 样本；
   - `swordaxis`：`(0.0064, 0.9996, -0.0277)`（blade，柄→尖）。
   重建日志：`I (977) main: CALIB RESTORE done: ... complete=1 ...`、
   `CALIB RESTORE readback OK`；`bias_load` 回读出 `-20 / 23 / 22`。
   恢复用的临时代码已从最终源码移除。
2. 恢复后的 NVS 备份：
   `_backup\Sword\20261219-173049\nvs-calibrated-20261219.bin`（24,576 B）。
3. **流程改为**：已有标定的板子只烧 app 到 `0x10000`；合并 bin 只用于空板/工厂首烧。
   刷前/刷后备份 NVS：

   ```powershell
   esptool --chip esp32s3 --port COM4 read-flash 0x9000 0x6000 nvs.bin
   esptool --chip esp32s3 --port COM4 write-flash 0x10000 firmware.bin
   ```

**验证结果**：`bsp_mpu6050_calibration_complete()` 已返回 1，`bias_load/axis_load`
回读成功。后来 MPU6050 接回、集成屏幕后启动正常固件，日志为：

```text
I (7238) mpu6050: WHO_AM_I = 0x74
I (7388) mpu6050: sword axis loaded from NVS: (0.006, 1.000, -0.028)
I (7390) mpu6050: bias loaded from NVS: -20 / 23 / 22  (recorded at boot #3, now #9, 6 boot(s) ago, 39.0 C)
I (7393) sword: factory calibration OK -- boot calibration skipped (the player does nothing)
```

这确认了恢复的零偏/轴向记录能通过正常固件的启动校验。之后 app-only 烧录保持 NVS，
最终启动读回 `NON_FF_BYTES=612`（无标定数据时是 `NVS_ALL_FF=True`）。

> 记入 `SWD-0033`。`AGENTS.md`、README、`AI-上下文恢复.md` 和
> `Shared DataBase\固件与算法共识.md` 都已写明“已标定板只烧 app”。

---

## 6.11 TFT 接进正常固件（2026-12-19）

用户确认屏幕 OK 后，选择“把屏幕接进正常固件（保留 IMU + 灯带，同时显示）”。
屏幕内容保持原来的两张图每 3 秒轮播，不跟动作联动。

### 实现

- 新增 `TFT_SLIDESHOW_ENABLE=1`（默认），`TFT_DEMO_ENABLE=0`：
  - 集成模式：正常固件照常运行，另加一个低优先级 `tft_task`；
  - 独立测屏：`TFT_DEMO_ENABLE=1` 时仍只跑屏幕、绕过 `app_init`；
  - 两个宏都 0：完全不链接屏幕代码。
- `main.c` 的 `tft_demo_loop()` 改成 `tft_task(void *)`，测屏和集成共用；
  - 任务参数：core 1、优先级 2、栈 4096 B；
  - 在 `app_init()` **之前**创建：先分配好 115,200 B 内部 DMA 缓冲，
    屏幕在 200 颗 WS2812 自检期间也亮；初始化失败时任务退出，剑功能继续；
  - IMU（10）/ LED（5）优先级不变，`app_event` 仍只由这两个任务访问。
- 屏幕任务与 IMU/LED 并行后，串口调参日志仍保持 500ms 周期（见启动日志时间戳）。

### 构建与运行

集成模式（当前）编译通过、零 warning：

```text
Flash 17.8% (559941 / 3145728 bytes)
RAM    6.0% (19692 / 327680 bytes)  + 运行时 115200 B DMA 帧缓冲
```

合并 bin **625,904 B**，SHA256
`A8F6A43EF035DD00CA58BA5B92214BB2E430F5C896F6AD52E23863DB2493CD63`。
最终只烧 app 到 `0x10000`（保留 NVS），串口同时出现：

```text
I (729)  tft: GC9A01 240x240 ready: SCLK=12 MOSI=11 CS=10 DC=9 RST=8 BLK=7, SPI=40 MHz, MADCTL=0x48
I (731)  main: TFT slideshow: 2 image(s), 3000 ms per image
I (797)  main: TFT slideshow: image 1/2
I (996)  ws2812: init ok: 200 LED(s) on GPIO48, T0H=400ns T1H=800ns
I (3829) main: TFT slideshow: image 2/2
I (7238) mpu6050: WHO_AM_I = 0x74
I (7393) sword: factory calibration OK -- boot calibration skipped (the player does nothing)
I (7563) main: tasks started on core 1 (imu 200Hz, led 62Hz)
I (8044) main: tilt=+0.87 T=0.00 C=0.00 L=0.00 | peak 0.00/0.00/0.00 | fire=0
```

最终日志：`D:\My_Project\_backup\Sword\20261219-181415\tft-integrated-final-2026-12-19.log`。
读回 NVS 仍有数据（`NON_FF_BYTES=612`）；MPU 接回后恢复了零偏/轴向加载并跳过上电标定。
屏幕集成后的实际画面由用户复核（图像/驱动与已实测 OK 的台架模式完全相同）。

---

## 7 遗留问题与下一步

| 项目 | 状态 | 备注 |
|---|---|---|
| 板子 / 灯带到货 | **已到（12-14）** | 200 颗/米 5V 灯带；板子是成品最小系统板 |
| 首次上电验证 | **✅ 已通过（12-14）** | 探灯三颗（红/绿/蓝）按预期亮，见 §6.5 |
| 烧录/串口 | **✅ 已通** | 用 **COM 口**（CH343 → COM4），USB 口是厂家 TinyUSB demo |
| 整条 200 颗逐颗自检 | **流水灯版已烧录（12-14）** | `WS2812_PROBE_FLOW_ENABLE=1`，见 §6.6；看有没有死灯 |
| MPU6050 接线 | **✅ 已通（12-14）** | `WHO_AM_I=0x74`（兼容片）；SDA=GPIO4、SCL=GPIO5、AD0→GND |
| 姿态解算符号/命名 | **✅ 已理顺（12-15）** | `blade`/`up`、`SWORD_AXIS_Y=+1`、NVS `SWA2`；见 §6.8 |
| 竖直姿态手工校准 | **✅ 已通过（12-15 重标）** | 轴向 `(0.006,1.000,-0.028)`，误差 1.6°；重启走 `factory calibration OK -- boot calibration skipped` |
| TFT 圆屏 | **✅ 台架实测 OK + 已集成进正常固件（12-19）** | 1.28 寸 GC9A01，`TFT_DEMO_ENABLE=0` / `TFT_SLIDESHOW_ENABLE=1`；与 IMU/LED 并行；接线见 §6.9 / §6.11 / README §9 |
| NVS 标定（整包烧录被清后恢复） | **✅ 记录重建并在正常固件验证（12-19）** | MPU 接回后 `WHO_AM_I=0x74`、bias/axis 加载成功、`factory calibration OK -- boot calibration skipped`；备份 `nvs-calibrated-20261219.bin`；见 §6.10 / SWD-0033 |
| 阈值标定 | 待做 | 计划录真实挥剑数据，按分布定阈值，替代手调 |
| 音频 | 空实现 | 建议 I2S + MAX98357A，16MB Flash 直接存音频，扔掉 JQ8900 |
| 字库 / 动画 / 动作库 | 待素材 | 接口已就位 |
| WiFi 调参网页 | 可选 | 手机看实时特征值、现场改阈值 |
| PCB 布局 | 待做 | 屏幕 J401 与 W25Q256 已进 P4 原理图；板级布局、屏幕机械位置/朝向待定 |

---

## 附录 A 上电日志对照

```
storage: kv 0/24 KB, assets ready 0/13248 KB
mpu6050: WHO_AM_I = 0x68
mpu6050: calibration window 1/3 -- KEEP THE BOARD STILL for 1000 ms ...
mpu6050: calibrated OK: bias = -12 / 7 / 3 LSB
         (gyro noise 0.18 dps, acc noise 0.0039 g, 185 samples, 31.2 C)
mpu6050: sword axis MEASURED: (0.0087, 0.9999, -0.0125)  [dot=0.999]
sword:   gyro bias: FRESH (measured this boot, 1 attempt(s))
sword:   sword axis: MEASURED (0.009, 1.000, -0.013), mounting error 1.0 deg
main:    tasks started on core 1 (imu 200Hz, led 62Hz)
```

灯语：绿闪（自检）→ 红常亮（标定中）→ 绿（成功）/ 黄（用旧值）/ 红闪 3 次（失败）→ 青莲青呼吸

---

## 附录 B 常用命令

```powershell
# 0) 每次都先设这一句（国内 pip 必需）
$env:PIP_CONFIG_FILE = "$env:TEMP\pip-mirror.ini"
$pio = "C:\Users\CD\.platformio\penv\Scripts\pio.exe"

# 1) 编译
& $pio run -d "D:\My_Project\Sword\ESP32_S3"

# 2) 烧写
& $pio run -d "D:\My_Project\Sword\ESP32_S3" -t upload

# 3) 串口日志
& $pio device monitor -d "D:\My_Project\Sword\ESP32_S3"

# 4) 导出技术文稿 Word
python tools/md2docx.py docs/ESP32-S3-V1-技术文稿.md docs/ESP32-S3-V1-技术文稿.docx
```

改过 `sdkconfig.defaults` 或 `partitions.csv` 之后，必须先删掉
`sdkconfig.esp32-s3-devkitc-1` 再编译，否则不会重新生成配置。

---

## 附录 C 踩坑索引

本次迁移积累的坑，均已写入记忆库 `D:\My_Project\_memory`：

| 编号 | 一句话 |
|---|---|
| SWD-0016 | 加速度绝对不能扣零偏 —— 重力是唯一绝对参考系 |
| SWD-0021 | IDF 6.x 的 FreeRTOS tick 默认 100Hz，`pdMS_TO_TICKS(5)` 算成 0，200Hz 采样静默失效 |
| SWD-0022 | MEMS 零偏不能存 Flash 一次了事；上电标定必须先做运动检测 |
| SWD-0023 | 剑身轴向只能竖直姿态标定，平放信息量不足（换朝向也没用） |

另外两条工程细节：

1. **`partitions.csv` 必须是纯 ASCII** —— PlatformIO 用系统 locale（中文 Windows 是 GBK）
   解析它，写中文注释直接 `UnicodeDecodeError` 构建失败。
2. **IDF 6.x 改名**：`components/newlib` → `components/esp_libc`，
   `CONFIG_NEWLIB_NANO_FORMAT` → `CONFIG_LIBC_NEWLIB_NANO_FORMAT`。
   后者开着的时候 `%f` 输出空字符串，而且**写错符号名不报错**，Kconfig 默默忽略。
