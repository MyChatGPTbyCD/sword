# Sword · 青莲剑宗·光剑

一把 DIY 光剑的固件工程：WS2812B 灯带 + MPU6050 六轴，靠挥剑识别出 **刺 / 云 / 撩** 三招，触发对应灯效（音效预留）。

> **当前主线是 ESP32-S3 版**，代码在 [`ESP32_S3/`](ESP32_S3/)。
> STM32 版（[`ARM/`](ARM/)）是上一代实现，保留作参考，两套代码完全独立、互不影响。
>
> 📖 ESP32-S3 版的完整工程手册（每个文件干什么、88 个函数逐个说明、改东西去哪改、故障排查）：
> [`ESP32_S3/README.md`](ESP32_S3/README.md) · [`ESP32_S3/docs/index.html`](ESP32_S3/docs/index.html)

## 硬件

| 部件 | 型号 | 接法 |
|---|---|---|
| 主控 | ESP32-S3-WROOM-1 **N16R8**（16MB Flash + 8MB PSRAM） | 成品最小系统板 |
| 灯带 | WS2812B ×200（5V 灯带） | **GPIO48**，RMT 外设驱动，亮度上限 35/255 |
| 传感器 | MPU6050 | **GPIO4/5**，I2C 400kHz |
| 调试 | 串口 115200（GPIO43/44）或原生 USB（GPIO19/20） | |

> N16R8 的 GPIO26~32 被片内 Flash 占用、GPIO33~37 被八线 PSRAM 占用，都不能用；
> GPIO0/3/45/46 是 strapping 脚，GPIO19/20 是 USB，默认别动。

## 当前进度

- [x] MPU6050 驱动（ESP-IDF `i2c_master` 新驱动）+ 零偏标定（运动检测 + 重试 + NVS 兜底）
- [x] 剑身轴向 `blade` 自动标定 + 商品模式（已标定则开机跳过标定，玩家零操作）
- [x] WS2812B 200 颗驱动（RMT 外设，同步发送不丢帧）+ 开机逐颗自检 + 探灯/流水灯台架模式
- [x] 姿态解算 + 三招判定（ESP32-S3 主线；`app_imu.c` / `app_gesture.c` 已独立重构，ARM 只作参考）
- [x] 事件队列 + 灯效渲染 + 音效接入点
- [x] FreeRTOS 双任务：`imu_task` 200Hz、`led_task` 60fps，同核 core 1
- [x] 非易失存储：NVS（标定 / 设置）+ SPIFFS 12.94MB（字库 / 动画 / 动作库）
- [x] 串口实时调参日志（每 500ms 打三招强度与峰值）
- [ ] 三招（刺 / 云 / 撩）系统实测 + 数据驱动阈值标定
- [ ] 音频：`bsp_audio.c` 目前是空实现，计划换 I2S + MAX98357A
- [ ] 200 段灯效（当前 22 段）、电量显示、用户按键、WiFi 调参网页

> **真机验证（2026-12-14 首板）**：CH343 COM 口烧录成功，PSRAM 8MB / Flash 16MB；
> 200 颗灯带探灯（首/中/尾 红/绿/蓝）和开机逐颗自检通过；MPU6050（`WHO_AM_I=0x74`）
> 零偏标定与轴向标定成功（轴向误差 4.9°）并写入 NVS；重启直接
> `factory calibration OK -- boot calibration skipped`。
>
> **2026-12-15 更新**：符号/命名统一为 `blade`（柄→尖）/`up`（加速度计静止方向，向上），
> `SWORD_AXIS_Y=+1`、NVS `SWA2`；重标轴向 `(0.006,1.000,-0.028)`、误差 1.6°，重启跳过标定通过。

## 仓库结构

```
Sword/
├── ESP32_S3/              ★ 当前主线：ESP32-S3 固件（PlatformIO + ESP-IDF）
│   ├── src/               平台层 main.c + bsp/（驱动）+ app/（业务）
│   ├── include/           对应头文件
│   ├── docs/              工程手册 index.html / 技术文稿 / AI 上下文恢复
│   ├── bin/               合并好的单文件固件，可直接烧
│   ├── partitions.csv     分区表：nvs 24KB + factory 3MB + storage 12.94MB
│   └── platformio.ini     工程配置
├── ARM/                   STM32F103 旧版（Keil MDK 工程），仅作参考
├── Problems/              开发踩坑记录
├── Doc/                   问题排查文档
└── 硬件资料/ REF/          芯片手册、参考图（版权资料，大部分不入库）
```

> PCB 工程还在设计，暂不入库。

### 分层规则

`app/` 里**不许出现** `esp_*` / `gpio` / `rmt` / `driver/` / `freertos/` / `ESP_LOG` 等平台符号；
日志走 `bsp_log.h` 的 `BSP_LOGI`，时间走 `bsp_time.h`，硬件统统走 BSP 层。

## 编译 / 烧写（ESP32-S3）

```powershell
$pio = "C:\Users\CD\.platformio\penv\Scripts\pio.exe"
$env:PIP_CONFIG_FILE = "$env:TEMP\pip-mirror.ini"   # 国内网络必需，否则 ESP-IDF 建 venv 会卡住

& $pio run -d ".\ESP32_S3"               # 只编译（约 76 秒）
& $pio run -d ".\ESP32_S3" -t upload     # 编译 + 烧写
& $pio device monitor -d ".\ESP32_S3"    # 串口日志，115200
```

不想装 PlatformIO 的话：`ESP32_S3/bin/sword_s3_firmware_16MB.bin` 是已经合并好的单文件，
用乐鑫 Flash Download Tool 烧到 `0x0`，芯片选 ESP32-S3、Flash 选 16MB 即可。

> 改过 `sdkconfig.defaults` 之后，要先删掉 `sdkconfig.esp32-s3-devkitc-1` 再编译，否则不生效。

## STM32 旧版（ARM/）

第一代实现，STM32F103C8T6 核心板验证、原计划迁到 STM32G030F6P6，需要 Keil MDK 5 和 CubeMX。

- 灯带用 TIM3_CH1 + DMA 拼 PWM 槽，I2C1 读 MPU6050，JQ8900 语音模块走 USART1
- 工程：`ARM/Sword/MDK-ARM/Sword.uvprojx`，CubeMX 工程 `ARM/Sword/Sword.ioc`
- 编译前在 Keil 里勾上 **Use MicroLIB**，否则 `printf` 会卡在 `BKPT 0xAB`

架构换成 ESP32-S3 的主要原因是：RMT 外设直接描述 WS2812 时序（不用拼 PWM 槽）、
FreeRTOS 天然多任务、串口日志能直接打浮点数，标定阈值比 Keil Watch 窗口方便太多。

## 踩坑记录

`Problems/问题记录.md` 里是开发过程中踩的坑：CubeMX 初始化顺序、WS2812B 接线、DMA 宽度、
HAL_BUSY、MPU6050 通信、Keil 的 MicroLIB / error 35，以及 ESP-IDF 的 tick 频率、
PlatformIO 装包卡死、pip 镜像等。

## License

MIT，见 [LICENSE](LICENSE)。
