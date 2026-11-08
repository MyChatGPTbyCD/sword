# Sword · 青莲剑宗·光剑

一把 DIY 光剑的底层固件。STM32 + WS2812B 灯带 + MPU6050 六轴，先把驱动跑通，业务逻辑（挥动识别、灯效状态机）还在做。

> 状态：WIP。目前完成 WS2812B 单颗点亮、MPU6050 六轴原始数据读取，还没有完整的灯效和动作识别。

## 硬件

| 部件 | 型号 | 说明 |
|---|---|---|
| 主控（验证） | STM32F103C8T6 核心板 | 前期逻辑验证 |
| 主控（定型） | STM32G030F6P6 | 最终形态，打样后迁移 |
| 灯带 | WS2812B | TIM3_CH1（PA6）+ DMA |
| 传感器 | MPU6050 | I2C1，手上的兼容片 WHO_AM_I = 0x74 |
| 调试器 | ST-Link V2 | SWD |

## 当前进度

- [x] WS2812B 单颗点亮（PWM + DMA）
- [x] MPU6050 六轴原始数据读取（I2C）
- [ ] 姿态解算 / 挥动识别
- [ ] 灯效状态机
- [ ] 迁移到 STM32G030F6P6

## 目录

```
ARM/Sword/
├── Core/          # 应用代码（main.c、外设初始化、中断）
├── Drivers/       # STM32F1 HAL + CMSIS（DSP/Lib/NN 未入库，本工程用不到）
├── MDK-ARM/       # Keil 工程，打开 Sword.uvprojx
└── Sword.ioc      # CubeMX 工程
Problems/          # 踩坑记录
Doc/               # 问题排查文档
```

## 编译

1. Keil MDK 5 打开 `ARM/Sword/MDK-ARM/Sword.uvprojx`
2. `Options for Target -> Target` 勾选 **Use MicroLIB**（不勾的话 printf 会卡在 `BKPT 0xAB`）
3. Debug 选 ST-Link；CubeMX 的 `SYS -> Debug` 必须是 **Serial Wire**
4. F7 编译，F8 下载

芯片数据手册（MPU6050、STM32G030）有版权，没放进仓库，需要的话去 ST 和 InvenSense 官网下。

## 踩过的坑

`Problems/问题记录.md` 里是开发过程中踩的坑：CubeMX 初始化顺序、WS2812B 接线、DMA 宽度、HAL_BUSY、MPU6050 通信、Keil 的 MicroLIB / error 35 等。

## License

MIT，见 [LICENSE](LICENSE)。
