# Sword（青莲剑宗·光剑）

## 开工前必做

0. **改任何代码前先备份**（铁律 SWD-0015）：把要动的文件整份复制到 `D:\My_Project\_backup\Sword\<YYYYMMDD-HHMMSS>\`，确认副本非空再动手。没备份不许改。
1. **读 `D:\My_Project\Sword\Shared DataBase\` 下与你任务相关的 `.md`** —— 这个目录是**多个 AI 对话之间的公共信息库**，别的对话改了什么只写在这里。
   - `硬件设计共识.md`（硬件真源：主控/灯珠/电池/引脚/结构）、`固件与算法共识.md`（代码真源：工程/引脚/分区存储/标定/NVS 布局/未决项）
   - 状态标记 **✅ 已定 / 🟡 建议（别当事实）/ ⬜ 待定**；和代码对不上时，别猜，看它写了什么
2. **读 `ESP32_S3/docs/AI-上下文恢复.md`** —— 上下文被压缩过的话，这一份最重要。
3. 读 `D:\My_Project\_memory\INDEX.md`。
4. `python D:\My_Project\_memory\tools\mem.py brief --project sword`。
5. 改驱动或调硬件前，先看对应 ID 的条目（编号见 INDEX.md）。

## 项目事实

- **当前主线：ESP32-S3-WROOM-1-N16R8**，工程 `ESP32_S3/`
  - 工具链：PlatformIO + ESP-IDF 6.1 + xtensa-esp-elf-gcc —— **不需要 Keil**
  - 编译：`pio run -d ESP32_S3`，详见 `ESP32_S3/README.md`
- **STM32F103C8T6 版：`ARM/Sword/`（已暂停，保持可编译，不要改）**
  - 工具链：STM32CubeMX + Keil MDK 5
- 外设：WS2812B（ESP32 用 RMT / STM32 用 TIM3+DMA）、MPU6050（I2C）、
  音效（ESP32 目前空实现 / STM32 用 JQ8900）
- 存储：ESP32 无片内 Flash，16MB 在模组封装内；NVS(24KB) + storage(12.94MB 资产)
- 三份文档（都在 `ESP32_S3/docs/`）：
  - `index.html` —— 工程结构手册，人看
  - `ESP32-S3-V1-技术文稿.md` / `.docx` —— 技术文稿，**每次改动后更新**
  - `AI-上下文恢复.md` —— AI 上下文恢复，AI 看
- `SI/` 是 Source Insight 索引缓存，`芯片资料/`、`硬件资料/` 是数据手册，不用改

## 动手时守住的几条

- 业务层（`app/`）不出现 `esp_*`、`gpio`、`rmt`、`i2c`、`nvs_`、`spiffs`、`HAL_*`、
  `htim3`、`GPIO_PIN_x`、`freertos/`、`ESP_LOG` —— 硬件操作走 BSP（SWD-0013）
- 中断回调里只置标志位，运算放主循环/任务（SWD-0014）
- **ESP32-S3 是主线**（2026-12-15 用户明确）：ARM 版只是借鉴参考。四个算法文件**不再要求**
  与 ARM 逐字节一致；`app_imu.c` / `app_gesture.c` 已于 2026-12-15 独立修改（`app_light.c` /
  `app_event.c` 仍相同）。改完更新技术文稿和共享共识
- **加速度绝对不扣零偏**（SWD-0016）—— 重力是唯一绝对参考系
- `partitions.csv` 必须是**纯 ASCII**（PlatformIO 用系统 locale/GBK 解析，中文注释会构建失败）
- 改 `sdkconfig.defaults` 或 `partitions.csv` 后，要删掉 `sdkconfig.esp32-s3-devkitc-1` 再编译
- ESP32 上两个任务必须**同核**（`app_event` 是无锁 SPSC 环形缓冲），要跨核先换 `xQueue`
- **已有标定的板子升级只烧 app 到 `0x10000`**（SWD-0033）：`bin\sword_s3_firmware_16MB.bin`
  从 `0x0` 整包烧会把 `0x9000` 的 NVS 标定区写成 `0xFF`；合并 bin 只用于空板/工厂首烧。
  烧写前先备份 NVS（`read-flash 0x9000 0x6000`）
- CubeMX 重新生成会覆盖 `ARM/` 下 `main.c` 的手改，改完记得挪到 USER CODE 区

## 收工

1. 新坑 → `_memory/pitfalls/sword/` → `python tools/mem.py index`
2. **更新技术文稿**：改 `ESP32_S3/docs/ESP32-S3-V1-技术文稿.md`，
   然后在 `ESP32_S3/` 下跑
   `& "C:\Users\CD\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe" tools\md2docx.py docs\ESP32-S3-V1-技术文稿.md docs\ESP32-S3-V1-技术文稿.docx`
   （**别用系统 `python`** —— 它没装 python-docx，会报 `No module named 'docx'`）
3. 有实质决定 / 新踩的坑 → 补充 `ESP32_S3/docs/AI-上下文恢复.md`
4. 目录或结构变了 → 更新 `ESP32_S3/docs/index.html`
5. 代码有改动 → 重新 `pio run` + 合并 bin（命令见上下文恢复手册第 11 节）
6. **改动影响别的对话 → 写进 `Shared DataBase\` 对应共识文件**（改别人的文件必须在它末尾「变更记录」加一行，不许静默覆盖）。
   典型：改了灯珠数量/引脚/亮度、定了新的硬件选型、改了标定机制、定了素材格式。
   只写结论，不写过程。
