# 青莲剑宗·光剑 — ESP32-S3 固件

STM32（`../ARM/`）版本的移植。两套代码**完全独立**，互不影响。

> 📖 **完整工程结构手册见 [`docs/index.html`](docs/index.html)**
> （浏览器打开：每个文件干什么、56 个函数逐个说明、改东西去哪改、编译命令、故障排查）

- 主控：ESP32-S3-WROOM-1-**N16R8**（16MB Flash + 8MB 八线 PSRAM）
- 板子：成品最小系统开发板
- 工具链：PlatformIO + ESP-IDF 6.1 + xtensa-esp-elf-gcc 15.2.0
- **不需要 Keil**（Keil 只支持 ARM 内核，ESP32-S3 是 Xtensa LX7）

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

不想装 PlatformIO 的话，`bin\sword_s3_firmware_16MB.bin` 是已经合并好的单文件，
用乐鑫 Flash Download Tool 烧到 `0x0`，芯片选 ESP32-S3、Flash 选 16MB 即可。

---

## 二、目录结构

```
ESP32_S3/
├── platformio.ini          工程配置（板子、框架、头文件路径）
├── sdkconfig.defaults      硬件配置（16MB Flash / 八线 PSRAM / 240MHz / 1kHz tick）
├── bin/                    合并后的可烧写固件
├── include/
│   ├── bsp/                驱动层头文件
│   └── app/                业务层头文件
└── src/
    ├── main.c              平台层：起 FreeRTOS 任务 + 调试日志
    ├── bsp/
    │   ├── bsp_time.c      esp_timer 时间基准
    │   ├── bsp_ws2812.c    WS2812B（RMT 外设）
    │   ├── bsp_mpu6050.c   MPU6050（i2c_master 新驱动）
    │   └── bsp_audio.c     音效（当前空实现，只打日志）
    └── app/
        ├── app_imu.c       姿态解算（与 ARM 版逐字节相同）
        ├── app_gesture.c   三招判定（与 ARM 版逐字节相同）
        ├── app_light.c     灯效渲染（与 ARM 版逐字节相同）
        ├── app_event.c     事件环形缓冲（与 ARM 版逐字节相同）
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

两个任务都钉在 **core 1**（APP_CPU），core 0 留给 WiFi/BT。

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
| 主循环 | `while(1)` 轮询限流 | FreeRTOS 两个任务 |
| 调试 | Keil Watch 窗口 | **串口日志**（`%.2f` 直接打） |
| 音频 | JQ8900（USART1） | 暂时没有，空实现 |

灯带驱动行为差异：ARM 版是异步 DMA、发不完丢帧；ESP32 版是**同步等完成**
（一帧约 1.1ms），因为调用方是独立任务，等一下不影响别的活，换来绝不丢帧。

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

```
~200ms  IDF 启动日志
        ======== 青莲剑宗·光剑 / ESP32-S3 ========
        绿色闪一下（WS2812 自检；1 颗灯时亮 300ms）
        keep the board STILL for 1000 ms, calibrating gyro ...
        ← 这一秒别碰板子
        calibrated N samples, bias = x / y / z
        init done, ~2000 ms
        tasks started on core 1
        ↓ 每 500ms 一行调参日志
```

传感器没接或通信失败会：**灯常亮红色** + 日志 `MPU6050 init failed`。

---

## 八、还没做的

- [ ] 音频（现在 `bsp_audio.c` 是空实现）。可选方案：I2S + MAX98357A，
      16MB Flash 直接存音频，把 JQ8900 彻底扔掉
- [ ] 41 颗灯珠焊完后，把 `WS2812_LAYOUT` 改成 `WS2812_LAYOUT_U41`
- [ ] 数据驱动的阈值标定：录真实挥剑数据 → 按分布定阈值，不再手调
- [ ] WiFi 调参网页（手机上看实时特征值、现场改阈值）
