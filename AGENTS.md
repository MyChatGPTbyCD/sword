# Sword（青莲剑宗·光剑）

## 开工前必做

0. **改任何代码前先备份**（铁律 SWD-0015）：把要动的文件整份复制到 `D:\My_Project\_backup\Sword\<YYYYMMDD-HHMMSS>\`，确认副本非空再动手。没备份不许改。
1. 读 `D:\My_Project\_memory\INDEX.md`。
2. `python D:\My_Project\_memory\tools\mem.py brief --project sword`。
3. 改驱动或调硬件前，先看对应 ID 的条目（编号见 INDEX.md）。

## 项目事实

- 主控：STM32F103C8T6 核心板（逻辑验证）→ STM32G030F6P6（最终形态）
- 外设：WS2812B 灯带（TIM3_CH1 / PA6 / DMA）、MPU6050（I2C1）、USART1
- 工具链：STM32CubeMX + Keil MDK 5 + Source Insight
- 工程：`ARM/Sword`（CubeMX 工程，`Core/`、`Drivers/`、`MDK-ARM/`）
- `SI/` 是 Source Insight 的索引缓存，`芯片资料/` 是数据手册，都不用改

## 动手时守住的几条

- 业务层不出现 `HAL_*`、`htim3`、`GPIO_PIN_x`，硬件操作走 BSP（SWD-0013）
- 中断里只置标志位，运算放主循环（SWD-0014）
- CubeMX 重新生成会覆盖 `main.c` 里的手改，改完记得挪到 USER CODE 区

## 收工

新坑 → `_memory/pitfalls/sword/` → `mem.py index`。
