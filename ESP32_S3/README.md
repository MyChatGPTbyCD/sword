# 青莲剑宗·光剑 — ESP32-S3 固件

STM32（`../ARM/`）版本的移植。两套代码**完全独立**，互不影响。

> 📖 **完整工程结构手册见 [`docs/index.html`](docs/index.html)**
> （浏览器打开：每个文件干什么、函数逐个说明、改东西去哪改、编译命令、故障排查）

- 主控：ESP32-S3-WROOM-1-**N16R8**（16MB Flash + 8MB 八线 PSRAM）
- 板子：成品最小系统开发板
- 工具链：PlatformIO + ESP-IDF 6.1 + xtensa-esp-elf-gcc 15.2.0
- **不需要 Keil**（Keil 只支持 ARM 内核，ESP32-S3 是 Xtensa LX7）

> **真机状态（2026-12-14 首板；2026-12-15 符号重构后复测）**：COM 口（CH343 → COM4）烧录成功；PSRAM 8MB / Flash 16MB；
> 200 颗灯带探灯（首/中/尾 红/绿/蓝）与 200 颗上电逐颗自检通过（流水灯自检跑过，未逐颗核对死灯）；
> MPU6050（`WHO_AM_I=0x74`）零偏 + 剑身轴向标定成功并存入 NVS；重启走
> `factory calibration OK -- boot calibration skipped`。三招（刺/云/撩）系统实测还没做。
> 2026-12-15 符号/命名重构为 `blade`/`up`、`SWORD_AXIS_Y=+1`、NVS `SWA2`；竖直重标
> 轴向 `(0.006,1.000,-0.028)`、误差 1.6°，重启仍跳过标定、`tilt=+1.00`。
>
> **2026-12-19 屏幕台架**：1.28 寸 GC9A01 圆屏（240×240，蓝色方形 PCB、圆形屏）
> 的 BSP 和两张图片已经编进固件。**用户已实测显示正常**，现已接进正常固件：
> `TFT_DEMO_ENABLE=0`、`TFT_SLIDESHOW_ENABLE=1`，IMU / 灯带照常跑，屏幕在低优先级
> 任务里每 3 秒轮播一张。接线见第九节。
> MPU 接回后已重新验证：`WHO_AM_I=0x74`、NVS 里恢复的零偏/轴向加载成功，
> 正常固件走 `factory calibration OK -- boot calibration skipped`。

---

## 一、编译 / 烧写 / 看日志

```powershell
$pio = "C:\Users\CD\.platformio\penv\Scripts\pio.exe"
$env:PIP_CONFIG_FILE = "$env:TEMP\pip-mirror.ini"   # 见 SWD-0020，国内 pip 必需

# 编译（约 76 秒；改过 sdkconfig.defaults 后要先删 sdkconfig.esp32-s3-devkitc-1）
& $pio run -d "D:\My_Project\Sword\ESP32_S3"

# 板子插上后：编译 + 烧写
& $pio run -d "D:\My_Project\Sword\ESP32_S3" -t upload

# 串口日志（115200）
& $pio device monitor -d "D:\My_Project\Sword\ESP32_S3"
```

> ⚠️ **已有标定的板子升级：只烧 app 到 0x10000，别从 0x0 烧合并 bin。**
> 合并 bin 里 0x9000~0xF000 是 0xFF 填充，整包烧录会把 NVS 里的零偏/轴向一起清掉
> （SWD-0033）。只烧 app：
> ```powershell
> & "C:\Users\CD\.platformio\packages\tool-esptool\esptool.exe" `
>   --chip esp32s3 --port COM4 --baud 460800 `
>   --before default-reset --after hard-reset `
>   write-flash 0x10000 "D:\My_Project\Sword\ESP32_S3\.pio\build\esp32-s3-devkitc-1\firmware.bin"
> ```
> 刷前建议备份 NVS：`esptool --chip esp32s3 --port COM4 read-flash 0x9000 0x6000 nvs.bin`。

不想装 PlatformIO 的话，`bin\sword_s3_firmware_16MB.bin` 是已经合并好的单文件，
用乐鑫 Flash Download Tool 烧到 `0x0`，芯片选 ESP32-S3、Flash 选 16MB 即可。
（官网下载的工具已放在 `..\SW\工具\flash_download_tool\`，v3.9.11）
**这条整包烧录会清 NVS，只给空板/工厂首次上电用；已标定的板子不要用。**

> ★ **2026-12-14 时的正常固件**（两个 PROBE 宏都是 0）。
> 台架测试模式还在，想用就把 `WS2812_PROBE3_ENABLE`（三颗探灯）或
> `WS2812_PROBE_FLOW_ENABLE`（流水灯）置 1，测完改回 0 —— 任一为 1 时上电只做测试、不跑业务。
>
> ★ **2026-12-19 起正常固件已集成屏幕轮播**：`TFT_DEMO_ENABLE=0`、
> `TFT_SLIDESHOW_ENABLE=1`。IMU、灯带、屏幕同时跑；屏幕是低优先级任务。
> 需要单独测屏时才把 `TFT_DEMO_ENABLE` 置 1（此时 `main()` 绕过 `app_init()`，
> 只跑屏幕，SLIDESHOW 不生效）。

### 在 VS Code 里看代码（函数跳转）

只需要已装的 C/C++ 扩展（`ms-vscode.cpptools`），不用另外装插件。IntelliSense 依赖一份
编译数据库，这个文件已生成，**新增或删除源文件后重跑一次**：

```powershell
& $pio run -d "D:\My_Project\Sword\ESP32_S3" -t compiledb   # 生成 ESP32_S3\compile_commands.json
```

仓库根 `D:\My_Project\Sword\.vscode\c_cpp_properties.json` 和
`ESP32_S3\.vscode\c_cpp_properties.json` 都已指向它（打开根目录或打开 `ESP32_S3` 都能用）。
装完/改完配置后按 `Ctrl+Shift+P` → `Developer: Reload Window`。
注意不要用 `.pio\build\...\compile_commands.json`：那份是 ESP-IDF 的 CMake 导出的，
缺 `-Iinclude/bsp` 和 `-Iinclude/app`，项目内头文件还是跳不过去。

---

## 二、目录结构

```
ESP32_S3/
├── platformio.ini          工程配置（板子、框架、头文件路径、分区表）
├── sdkconfig.defaults      硬件配置（16MB Flash / 八线 PSRAM / 240MHz / 1kHz tick）
├── partitions.csv          分区表（纯 ASCII）：nvs 24KB + factory 3MB + storage 12.94MB
├── bin/                    合并后的可烧写固件
├── docs/                   文档（index.html / 技术文稿 / AI 上下文恢复）
├── tools/                  md2docx.py：技术文稿 Markdown → Word
├── include/
│   ├── bsp/                驱动层头文件
│   └── app/                业务层头文件
└── src/
    ├── main.c              平台层：起 FreeRTOS 任务 + 调试日志
    ├── bsp/
    │   ├── bsp_time.c      esp_timer 时间基准
    │   ├── bsp_ws2812.c    WS2812B（RMT 外设；开机自检 / 探灯 / 流水灯）
    │   ├── bsp_mpu6050.c   MPU6050（i2c_master；零偏 / 轴向标定）
    │   ├── bsp_storage.c   非易失存储（NVS + SPIFFS）
    │   ├── bsp_tft.c       1.28 寸圆屏 GC9A01（SPI，2026-12-19）
    │   ├── tft_images.c    两张 240×240 RGB565 图片（自动生成，230400 字节）
    │   └── bsp_audio.c     音效（当前空实现，只打日志）
    └── app/
        ├── app_imu.c       姿态解算（2026-12-15 独立重构：blade/up）
        ├── app_gesture.c   三招判定（配合符号重构，2026-12-15 已独立修改）
        ├── app_light.c     灯效渲染（目前仍与 ARM 版逐字节相同）
        ├── app_event.c     事件环形缓冲（目前仍与 ARM 版逐字节相同）
        └── app_sword.c     顶层编排（针对 RTOS 重写）
```

### 分层规则（SWD-0013）

`app/` 下**不许出现** `esp_*` / `gpio` / `rmt` / `driver/` / `freertos/` / `ESP_LOG` 任何符号。
日志走 `bsp_log.h` 的 `BSP_LOGI`，时间走 `bsp_time.h`，硬件统统走 BSP。

当前审计结果：**0 命中**。

---

## 三、引脚分配

| 功能 | GPIO | 说明 |
|---|---|---|
| WS2812 数据 | **48** | 板载 RGB 灯常见接法；不亮就依次改试 38 / 21 / 47 |
| MPU6050 SDA | **4** | 400kHz |
| MPU6050 SCL | **5** | |
| TFT SCLK / SDA(MOSI) | **12 / 11** | 屏幕启用时占用；已进 P4 原理图 J401 |
| TFT CS / DC / RES / BLK | **10 / 9 / 8 / 7** | 屏幕启用时占用（当前集成模式默认开启） |
| USB D- / D+ | 19 / 20 | 原生 USB，日志可走这里 |
| UART0 日志 | 43 / 44 | |

### ⚠️ N16R8 有五个脚是废的

- **GPIO26~GPIO32** —— 片内 Quad SPI Flash 占用
- **GPIO33~GPIO37** —— 八线（Octal）PSRAM 占用

实际可用：**0~18、21~25、38~42、47、48**。
另外 GPIO0/3/45/46 是 strapping 脚，GPIO19/20 是 USB，默认别动。

---

## 四、FreeRTOS 结构

ESP32 上 FreeRTOS 不是"要不要上"，而是地基 —— ESP-IDF 的内核就是它，
`app_main()` 本身就是一个 FreeRTOS 任务。

| 任务 | 核 | 优先级 | 周期 | 职责 |
|---|---|---|---|---|
| `imu_task` | 1 | 10 | 5ms（200Hz） | 读 MPU6050 → 姿态解算 → 三招判定 → push 事件 |
| `led_task` | 1 | 5 | 16ms（60fps） | 消费事件（光效+音效）→ 渲染 → RMT 发送 |
| `tft_task`（可选） | 1 | 2 | 每 3 秒切图 | 初始化 GC9A01，轮播两张图；不碰事件队列 |

前两个任务都钉在 **core 1**（APP_CPU），core 0 留给 WiFi/BT。屏幕任务优先级 2，
也在 core 1，只在 IMU/灯效阻塞时跑；没开屏幕时不会创建。

**为什么必须同核**：`app_event` 是无锁 SPSC 环形缓冲，靠 `volatile` 保证顺序。
同核时天然安全；一旦跨核，Xtensa 可能乱序，必须换成 `xQueue`。

---

## 五、和 ARM 版的差异

| 项目 | ARM（STM32F103） | ESP32-S3 |
|---|---|---|
| 编译 | Keil MDK | PlatformIO + ESP-IDF |
| 灯带 | TIM3 + DMA 拼 PWM 槽 | **RMT 外设**直接描述时序 |
| I2C | HAL_I2C_Mem_Read | `i2c_master_transmit_receive` |
| 时间 | HAL_GetTick | `esp_timer`（微秒级） |
| 主循环 | `while(1)` 轮询限流 | FreeRTOS 多任务（IMU/LED + 可选 TFT） |
| 调试 | Keil Watch 窗口 | **串口日志**（`%.2f` 直接打） |
| 音频 | JQ8900（USART1） | 暂时没有，空实现 |

灯带驱动行为差异：ARM 版是异步 DMA、发不完丢帧；ESP32 版是**同步等完成**
（200 颗一帧约 6ms），因为调用方是独立任务，等一下不影响别的活，换来绝不丢帧。

> **2026-12-15 起**：ESP32-S3 是唯一主线，ARM 版只作借鉴参考；不再要求两边逐字节同步。
> `app_imu.c` / `app_gesture.c` 已在符号重构中独立修改，`app_light.c` / `app_event.c` 目前仍相同。
> 以后按 ESP32-S3 需要独立改（改完更新技术文稿和共享共识）。

---

## 六、阈值调校

ARM 版"能用但不精准"，根因是阈值当初是拍的，没有数据支撑。
ESP32 版把中间量全打到串口，每 500ms 一行：

```
I (12345) main: tilt=-0.02 T=0.31 C=1.84 L=0.00 | peak 0.31/1.84/0.00 | fire=1
```

| 字段 | 含义 |
|---|---|
| `tilt` | 剑身姿态，+1 剑尖朝下，-1 朝上，0 水平 |
| `T` `C` `L` | 本拍三招的归一化强度，**≥1.0 才可能触发** |
| `peak` | 上电以来最大值 |
| `fire` | 累计触发次数 |

**读法：**

- 做一个刺，`peak` 只有 0.6 → `THRUST_ACC_TH_G` 定高了，往下调
- 不做动作，静止时值就接近 1.0 → 阈值定低了，往上调
- 云和撩同时冲到 1.0 → `CLOUD_HORIZ_RATIO` / `LIFT_VERT_RATIO` 要重新分界

所有阈值集中在 `include/bsp/bsp_config.h` 第四节，改完重编即可。

---

## 七、上电会看到什么

> ⚠️ 如果 `WS2812_PROBE3_ENABLE` 或 `WS2812_PROBE_FLOW_ENABLE` 打开，固件只会做台架测试
> （探灯 / 流水灯），**不会**走下面这套流程。两个都置 0 才看到下面这些。

灯语是主要的判断依据，**不看串口也能知道状态**：

```
~200ms  IDF 启动日志
        ======== 青莲剑宗·光剑 / ESP32-S3 ========
        storage: kv ... KB, assets ready ... KB
        ws2812: init ok: 200 LED(s) on GPIO48
        灯：★ 绿色逐颗扫过          <- 开机自检：200 颗每颗亮绿 25ms，约 5 秒

        --- 情况 A：首次上电 / NVS 里还没有标定 ---
        灯：★ 红常亮                <- 正在标定，别动
        mpu6050: calibration window 1/3 -- KEEP THE BOARD STILL for 1000 ms ...
        mpu6050: calibrated OK: bias = -12 / 7 / 3 LSB
                 (gyro noise 0.18 dps, acc noise 0.0039 g, 185 samples, 31.2 C)
        sword: gyro bias: FRESH (measured this boot, 1 attempt(s))
        灯：★ 绿                    <- 标定成功（亮 400ms）
        sword: sword axis: MEASURED (..., ...), mounting error X deg  <- 竖着标到时

        --- 情况 B：已经出厂标定（NVS 里零偏 + 轴向都在）---
        灯：★ 绿（150ms）           <- 直接进待机，玩家不用做任何事
        sword: factory calibration OK -- boot calibration skipped (the player does nothing)

        灯：青莲青呼吸              <- 进入待机
        sword: init done, ~6xxx ms
        tasks started on core 1 (imu 200Hz, led 60Hz)
        ↓ 每 500ms 一行调参日志
```

### 灯语对照

| 灯 | 含义 | 怎么办 |
|---|---|---|
| 红常亮 | 正在标定 | 别动，等它变 |
| **绿** | 标定成功 | 正常，可以开始玩 |
| **黄** | 没测成，用了上次存的值 | 能跑，但重新上电、放稳再标一次更准 |
| **红闪 3 次** | 彻底失败（零偏置 0） | 检查传感器 / 重来 |
| 红常亮不灭 | MPU6050 没通 | 查 I2C 接线 |

### 标定怎么摆最稳

**要求只有一个：静。**竖直不竖直完全不影响零偏精度 —— 陀螺只在真的转动时才输出非零，静止时朝哪个方向都一样。

按可靠度排序：

| 摆法 | 评价 |
|---|---|
| **平放桌面** | ⭐ 最稳。全长接触，没有任何转动的可能，**推荐** |
| 挂绳子自然垂直 | 可以，但**是个单摆**，摆动就是真实转动。必须等摆幅衰减，或者挂好后轻扶稳住再开机 |
| 握在手上 | 最差。手抖就是几 dps 的角速度 |

**挂绳子有个反效果**：单摆主要绕**水平轴**摆动，而那恰恰是陀螺 X、Z 两轴 —— 也就是说挂起来时，最需要测准的那两轴反而最不安分。平放桌面则三轴全静。

三种状态都会自动重试（最多 3 轮、每轮 1 秒），所以第一次窗口没过不用管，摆幅衰减完自然会过。

### 想让「必须竖直」成为硬条件

如果你就是想固定用挂绳子那套流程，可以在 `bsp_config.h` 打开：

```c
#define IMU_CALIB_REQUIRE_VERTICAL  1
```

打开后剑不是竖着（`|dot(blade, up)| < 0.90`）就判失败重测。**这是流程保险，不是提精度** —— 默认关闭，因为平放桌面同样有效。

### 加速度需要校准吗？—— 零偏不用，轴向必须

**加速度零偏不用校准**，这是能证明的：`acc_dyn = acc − acc_lpf` 是差值，零偏在两边同时出现、精确抵消；`tilt` 用单位化的 `up`，40 mg 零偏只造成 0.0008 的误差。

**但剑身轴 `blade` 的编译期默认值 `SWORD_AXIS_* = (0,1,0)`（柄→尖），而 IMU 是手工焊的，对位误差轻松 5~10°：**

| blade 偏角 | tilt 误差 | 占 0.50 门限 |
|---|---|---|
| 5° | 0.087 | 17% |
| **10°** | **0.174** | **34%** |
| 20° | 0.342 | 68% |

同样 0.0008 的误差，40 mg 零偏需要 blade 歪 **0.1°** 才能造成 —— **轴向比零偏敏感约 100 倍**。

### 所以挂绳子真正该用来做这个

**把剑竖直（剑尖朝下）保持静止：加速度计平均读数朝上，取反就是剑身 `blade`（柄→尖）。** 上电标定时会自动把它测出来存进 NVS：

```
1. 挂好剑，等它不摆了
2. 上电 → 红（标定中）→ 绿（成功）
3. 日志会告诉你焊歪了多少度：
   sword axis: MEASURED (0.009, 1.000, -0.013), mounting error 1.0 deg
```

只在**剑尖朝下**时才测（与编译期常数的带符号点积 > 0.90）。倒着挂不会触发，平放桌面也不会触发（`|tilt| ≈ 0`）—— **不会误测**。

测得的值每次上电自动加载，编译期常数只当兜底。想回到常数：调 `bsp_mpu6050_axis_erase()`。

### 标定失败了会怎样

日志会明确写原因，并自动重试：

```
mpu6050: window 1: BOARD IS SHAKING (gyro stddev 12.40 dps > 2.00), retry
mpu6050: window 2: BOARD IS ROTATING (acc stddev 0.0731 g > 0.0200), retry
mpu6050: all 3 attempts failed, falling back to STORED bias -12 / 7 / 3
sword: gyro bias: STORED (...)
```

标定成功的值会自动存进 NVS（Flash），所以**第一次上电之后就有兜底了**。

为什么要每次测、不能只存一次，见 `docs/index.html` 里「零偏标定」那一节。

---

## 八、非易失存储（NVS + 分区）

ESP32-S3 **没有片内 EEPROM**，16MB 片外 Flash 当 EEPROM 用。分成两条路：

| 用途 | 后端 | 分区 | 容量 |
|---|---|---|---|
| 陀螺零偏、剑身轴向、设置项 | **NVS** | `nvs` | 24 KB |
| 字库、二维小人动作库、动画帧、音效 | **SPIFFS** | `storage` | 约 13 MB |

统一接口在 `include/bsp/bsp_storage.h`：

```c
/* 小数据 */
bsp_storage_kv_set_versioned("gyrobias", MAGIC, &rec, sizeof(rec));
bsp_storage_kv_get_versioned("gyrobias", MAGIC, &rec, sizeof(rec));

/* 大文件：字库 / 动画 / 动作库 */
bsp_storage_asset_write("font/ascii8x16.bin", buf, len);
bsp_storage_asset_read ("font/ascii8x16.bin", buf, sizeof(buf), &got);
```

分区布局见 `partitions.csv`：

```
nvs       data  nvs     0x009000   24 KB
phy_init  data  phy     0x00F000    4 KB
factory   app   factory 0x010000    3 MB    <- 应用
storage   data  spiffs  0x310000  12.94 MB  <- 字库/动画/动作库
```

> ⚠️ `partitions.csv` **必须是纯 ASCII**。PlatformIO 用系统 locale（中文 Windows 是 GBK）解析它，
> 写中文注释会直接 `UnicodeDecodeError` 构建失败 —— 这个坑踩过一次。

将来的大容量 EEPROM 只换 `bsp_storage.c` 的实现，接口不变，上层不用动。

---

## 九、TFT 圆屏测试与集成（2026-12-19）

**实物**：1.28 寸圆形 TFT，240×240，驱动芯片 **GC9A01**。蓝色 PCB 是方形，
屏幕本身是圆形；8 针排针按板子丝印为 `GND VCC SCL SDA RES DC CS BLK`。
没有数据手册，初始化序列取自 Espressif `esp_lcd_gc9a01` v2.0.4 的默认表，
并按其测试工程配成 BGR + X 镜像 + 颜色反相。

**当前状态（已集成）**：正常固件照常跑 IMU、灯带，同时 `tft_task` 在低优先级
轮播两张图。当前配置 `TFT_DEMO_ENABLE=0`、`TFT_SLIDESHOW_ENABLE=1`；app-only 烧到
`0x10000` 后串口确认 TFT 初始化 + 轮播、WS2812 init、MPU `WHO_AM_I=0x74`、
`factory calibration OK -- boot calibration skipped` 全部同时出现。
**用户接屏上电后确认显示 OK**。

| `TFT_DEMO_ENABLE` | `TFT_SLIDESHOW_ENABLE` | 行为 |
|---|---|---|
| 0 | 1 | **当前**：正常固件 + 屏幕轮播；屏幕任务优先级 2，失败不影响剑功能 |
| 1 | 任意 | 独立测屏：只跑屏幕，不跑 IMU / 灯带 / 音频，也不碰 NVS |
| 0 | 0 | 正常固件，完全关闭屏幕 |

屏幕任务在 `app_init` 前创建，所以 200 颗灯约 5 秒自检期间屏幕也会亮；
两个宏都关闭时 `bsp_tft` / 图片数据也不会被链接。

集成启动日志：`_backup\Sword\20261219-181415\tft-integrated-final-2026-12-19.log`。
台架 demo 日志：`_backup\Sword\20261219-173049\tft-demo-final-2026-12-19.log`。

> 2026-12-19 首次烧录时用了从 0x0 的合并 bin，把 NVS 标定区也清了；已按 12-15
> 的日志恢复零偏/轴向并回读通过，现在是 **app-only** 烧录，NVS 保留。
> NVS 备份：`_backup\Sword\20261219-173049\nvs-calibrated-20261219.bin`。
> 集成后 MPU 接回，启动日志已确认 `factory calibration OK -- boot calibration skipped`。

### 接线（务必先断电）

| 屏幕排针 | ESP32-S3 | 说明 |
|---|---|---|
| VCC | 3V3 | 用 3.3V，不要接 5V |
| GND | GND | 共地 |
| SCL | GPIO12 | SPI 时钟 |
| SDA | GPIO11 | SPI MOSI（数据输入，不是 I2C） |
| RES | GPIO8 | 复位 |
| DC | GPIO9 | 数据/命令选择 |
| CS | GPIO10 | 片选 |
| BLK | GPIO7 | 背光，GPIO 高电平点亮 |

⚠️ 屏上的 `SDA` / `SCL` 是 SPI 的名字，**不是** MPU6050 的 I2C；不要接到 GPIO4/5。
这组 GPIO7~12 现在由正常固件里的屏幕任务占用，也已定稿到 P4 原理图 J401；
机械安装位置/朝向待 PCB 布局时定。

### 代码与图片

- `src/bsp/bsp_tft.c`、`include/bsp/bsp_tft.h`：GC9A01 SPI 驱动，全屏 115200 字节一次写
  （先 memcpy 到内部 DMA 缓冲）。
- `src/bsp/tft_images.c`：两张 240×240 RGB565（高字节在前），每张 115200 字节。
- `src/main.c`：`tft_task()` 同时服务独立测屏和集成模式——独立模式直接调用，
  集成模式在 `app_init` 前创建一个优先级 2 的 FreeRTOS 任务。
- 图片来自桌面 `1052.jpg_wh860.jpg` / `1057.jpg_wh860.jpg`，各居中裁 573×573 后
  缩到 240×240，保留原图中央水印。裁切预览：`docs/tft_crop_01_240.png`、
  `docs/tft_crop_02_240.png`。

### 画面不对时先改这里

都在 `include/bsp/bsp_config.h` 的 TFT 段：

| 现象 | 改哪个 |
|---|---|
| 画面左右反（镜像） | `TFT_MADCTL`，当前 `0x48` |
| 颜色发负（黑变白、白变黑） | `TFT_INVERT_COLORS`，当前 1 |
| 屏幕太花/不稳 | `TFT_SPI_HZ`，当前 40 MHz，可先降到 20 MHz |
| 加载黑屏 | 查 VCC/GND、BLK 是否高、排针顺序是否接反 |

要临时只测屏：把 `TFT_DEMO_ENABLE` 置 1 重烧；要彻底关掉屏幕：
`TFT_SLIDESHOW_ENABLE=0`。当前默认是正常固件 + 屏幕轮播，不需要再改。

---

## 十、还没做的

- [ ] 三招（刺 / 云 / 撩）系统实测 + 按实测 `peak` 数据重定阈值（目前阈值是手估的）
- [ ] 音频（现在 `bsp_audio.c` 是空实现）。建议方案：I2S + MAX98357A，
      16MB Flash 直接存音频，把 JQ8900 彻底扔掉
- [ ] 灯效精细度：当前 `BLADE_POS_NUM = 22` 段映射到 200 颗；要 200 段需改 `app_light.c`
      （2026-12-15 起 ESP32-S3 是主线，可独立改，不再要求与 ARM 一致）
- [ ] 字库 / 动画 / 动作库的素材进板流程（SPIFFS 镜像 vs 运行时写入，未定）
- [ ] 电量显示（ADC）/ 用户按键（引脚待定，还没进固件）
- [ ] WiFi 调参网页（手机上看实时特征值、现场改阈值）
