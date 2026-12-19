# AI 上下文恢复手册

> **这是给 AI 自己看的文件。** 对话被压缩或换会话之后，先读这一份，
> 再读 `docs/AI-交接-2026-12-14.md`（本次会话的交接单）、`docs/ESP32-S3-V1-技术文稿.md`
> 和 `D:\My_Project\_memory\INDEX.md`。
>
> 最后更新：2026-12-19 ｜ 每次有实质决定或踩坑就更新。

---

## 0 怎么用这份文件

> 0.1~0.3 是历史会话记录，里面的行数、符号约定、配置值是**当时状态**；
> **当前状态看 §0.6 和 §6。** 2026-12-15 后以 `blade`/`up`、`SWORD_AXIS_Y=+1`、NVS `SWA2` 为准。

0. 先看 `D:\My_Project\Sword\Shared DataBase\` —— **多个 AI 对话之间的公共信息库**。
   硬件看 `硬件设计共识.md`，代码看 `固件与算法共识.md`。这里的结论是**别的对话**写的，
   和本文冲突时：硬件类听它的，代码类听本文的。
1. 再读第 1~4 节（项目是什么、硬规则、用户偏好、他说过的话）
2. 再读第 5 节决策链和第 7 节踩坑，避免重复犯错或推翻已定结论
3. 第 11 节是常用命令，第 12 节是我犯过的错，**每次动手前扫一眼**

---

## 0.1 上一次会话记录（2026-12-06）

新会话从这里接手。这一天做的事，按时间顺序：

1. **确认迁到 ESP32-S3**，验证工具链（PlatformIO + ESP-IDF 6.1 + xtensa-gcc 15.2.0），
   建 `ESP32_S3/` 独立工程，`ARM/` 不动
2. **移植三层架构**：四个算法文件 `Copy-Item` 原样拷贝（哈希验证），重写 bsp 四件套
   （RMT / i2c_master / esp_timer / 空音频），`app_sword.c` 按 RTOS 拆分
3. **修 FreeRTOS tick**：默认 100Hz 导致 `pdMS_TO_TICKS(5)`=0，改为 1000Hz（SWD-0021）
4. **加 bsp_log**：业务层不再直接出现 `ESP_LOG`
5. **陀螺零偏标定重做**：三道运动判据 + 重试 + NVS 兜底 + 灯语（SWD-0022）
6. **剑身轴向 L̂ 自动标定**：竖直姿态测，平放做不到（SWD-0023）
7. **非易失存储层** `bsp_storage`：NVS(小) + SPIFFS(12.94MB 资产)，自定义 `partitions.csv`
8. **W25Q64 澄清**：SPI NOR Flash 不是 EEPROM（SWD-0024）
9. **商品化改造**：工厂标定 + 运行时零偏自动跟踪 + 已标定跳过开机标定（技术文稿 §4.5）
10. **建三份文档**：`index.html`（结构手册）、`ESP32-S3-V1-技术文稿.md/.docx`（V1.2）、本文件

**当前状态**：编译通过零 warning，固件 `bin/sword_s3_firmware_16MB.bin` 348.3 KB，
源码 23 文件 / 3874 行，算法层 4/4 与 ARM 版逐字节相同。
**一切硬件行为未验证** —— 板子下周到货。

**下一步**：烧 bin → 看串口前 10 行（PSRAM 8MB / IMU 识别）→ 竖直标定 → 三招实测记 `peak` 值。

---

## 0.2 上一次会话记录（2026-12-12）

这一天**没改一行代码**，全是文档与协作机制：

1. **建多对话共享库** `D:\My_Project\Sword\Shared DataBase\`
   - `README.md`（用户和别的对话定的规矩：只放结论、一主题一文件、改别人的文件要写变更记录、✅/🟡/⬜ 状态）
   - `硬件设计共识.md`（PCB 对话写的，硬件唯一真源：**200 颗灯珠**、ESP32-S3-N16R8、21700、TP4056）
   - **`固件与算法共识.md`（我写的，15 节，391 行）** —— 固件/算法唯一真源，
     重点：200 颗灯珠的固件缺口、引脚真源、分区与存储口径、标定架构、NVS 记录字节布局、九条未决
2. **`AGENTS.md` 加两条**：开工前必做第 1 条 = 读 Shared DataBase；收工第 6 条 = 改动影响别的对话就写回去
3. **发现一个真问题**（写文档时对着代码核出来的）：轴向自标定门限
   `SWORD_AXIS_AUTOCAL_MIN_DOT = 0.90` 是拿实测重力和**编译期常数 (0,1,0)** 比点积，
   即 `acos(0.9) = 25.8°`。装配偏超过 25.8° 就**永远测不到轴向**，串口无限报
   `sword axis NOT measured`。已写进 `固件与算法共识.md` §7.5/§13。
4. 顺手核对：源码 23 文件 / 3874 行、算法层 4/4 哈希相同、备份 11 个、固件 348.3 KB —— 都对得上
5. **未修的小错**：`ESP32_S3/README.md` 里还写"56 个函数"，实际 `index.html` 已更新到 86 个
6. **技术文稿升 V1.3**：§4.3.4 补上 26° 门限的副作用（装配偏 >26° 永远测不到），
   docx 已重导出（62 标题 / 23 表）
7. **踩到一个小坑**：`md2docx.py` 用系统 `python` 会报 `No module named 'docx'`，
   必须用 DSH 自带解释器 `C:\Users\CD\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe`
   （已写进 `AGENTS.md` 收工第 2 条）

**当前状态**：代码没动，仍然"编译通过、硬件行为未验证"，等板子。

---

## 0.3 最近一次会话记录（2026-12-14）

板子和灯带到货（**200 颗/米**、5V）。卖家不给原理图也不给下载器，自己解决。

1. **加了台架探灯模式**（新函数 `bsp_ws2812_probe_three()`）：`WS2812_PROBE3_ENABLE 1` 时
   只点亮 **LED0 红 / LED99 绿 / LED199 蓝**，其余全灭；`app_init` 之后 `for(;;)` 停住，
   不读 IMU、不标定、不跑灯效。回答三个问题：数据通不通、颗数对不对、方向对不对。
2. **灯珠参数第一次对准硬件**：`WS2812_LED_NUM` 1 → **200**、
   `WS2812_MAX_BRIGHTNESS` 255 → **35**（硬件共识 §2 的上限；200 颗 255 是 12A）。
3. **下载器**：从乐鑫官网下了 **Flash Download Tool 3.9.11**
   （`https://dl.espressif.com/public/flash_download_tool.zip`），解压在
   `D:\My_Project\Sword\SW\工具\flash_download_tool\`。
   但真正卡住的不是下载器，是**串口**：
   - 插 **USB 口**（原生 USB，GPIO19/20）：枚举成 `303A:4001`，跑的是厂家 **TinyUSB demo**
     （串口里在刷 `example: log -> USB`），**不是下载模式**，esptool 连不上
   - 插 **COM 口**：**CH343**（`1A86:55D3`→COM4），Windows **免驱**，esptool 直接能烧
4. 编译：探灯版 SUCCESS、零 warning、Flash 8.7% (272513)、RAM 5.9% (19216)、bin **330.5 KB**。
   探灯版变小是因为 `for(;;)` 之后的初始化被编译器当成不可达代码裁掉。
5. **更正一个旧数字**：源码真行数 23 文件 / **4146 行**（之前写的 3874 是 PowerShell 默认 GBK 解码吞换行造成的少算）；
   函数数 **87**（index.html 已同步）。
6. 技术文稿升 **V1.4**（新增 §6.5 首板台架验证），docx 已重导出。
7. **21:10 上板验证通过**：
   `esptool --chip esp32s3 --port COM4 --baud 460800 write-flash 0x0 bin\sword_s3_firmware_16MB.bin`
   → 338480 字节、哈希校验通过。启动日志：
   `octal_psram: Found 8MB PSRAM device`、`flash io: dio`、
   `ws2812: init ok: 200 LED(s) on GPIO48`、`probe3: LED0=RED, LED99=GREEN, LED199=BLUE`。
   **肉眼确认三颗亮（红/绿/蓝）** → RMT 时序、GPIO48、方向、200 颗全部确认。
   芯片 ESP32-S3 v0.2，MAC `1c:e4:cb:dd:25:a0`，Flash 16MB（Boya）。
8. **引脚位置（踩过一次）**：GPIO48 在 **47 和 45 之间**，靠近两个 Type-C 那一排
   （另一排 3V3/4/5/6/…没有 48，用户因此说"没有 48 这个口"）。
   板子有 `RST` / `BOOT` 两个按键；板载还有一个标 **RGB** 的灯珠，可能与 48 同线。
   标注照片：`D:\My_Project\Sword\硬件资料\ESP32-S3开发板-GPIO48位置.png`
9. 技术文稿升 **V1.5**（§6.5 补上板结果），docx 已重导出。
10. 小坑：用 .NET `SerialPort` 读日志时中文显示成 `????` —— 是默认 ASCII 解码，不是固件问题
11. **流水灯自检**（用户要求「玩一下」）：新增 `WS2812_PROBE_FLOW_ENABLE`，
    `WS2812_PROBE3_ENABLE` 置 0。光点带 **6 颗尾迹**从 LED0 走到 LED199，**20ms/步**，
    每圈换色 **红→绿→蓝**；亮度 `WS2812_PROBE_FLOW_BRIGHTNESS=200`（同时最多亮 6 颗，≈0.12A）。
    实现：`ws2812_pack()` 拆出 `ws2812_pack_cap(cap)`；新增 `bsp_ws2812_probe_flow_step(step)`；
    `app_sword.c` 加 `#elif WS2812_PROBE_FLOW_ENABLE` 分支。已烧录，日志确认 `PROBE FLOW mode`。
    用户灯带用 **18650 供电**。
12. **MPU6050 是 F103 用过的那个模块** —— 老资料在 `Problems\问题记录.md`（第三节）、
    `硬件资料\MPU6050\`。F103 时接 I2C1：**SCL=PB6、SDA=PB7、400kHz**；
    **当时这块兼容片 WHO_AM_I 返回 0x74**（不是 0x68，代码已兼容）；
    VCC 接 **3.3V**；模块丝印可能把 SCL/SDA 标反（换线试）；必要时 SDA/SCL 加 4.7k 上拉。
    ESP32 侧：**SDA=GPIO4、SCL=GPIO5、400kHz**（bsp_config.h）。
    **AD0 脚要接 GND** —— 地址选择脚：AD0=0 → 0x68（固件用的就是这个），AD0=1 → 0x69（不认）。
    F103 时用的就是 0x68，所以当时 AD0 也是拉低的；模块板载常有下拉，但别悬空。
13. 技术文稿升 **V1.6**（新增 §6.6 流水灯自检）。
14. **正常固件已烧，MPU6050 通了**（21:25）：两个 PROBE 宏归 0；模块是 F103 那块，
    VCC=3V3、GND、SDA=GPIO4、SCL=GPIO5、**AD0→GND**（地址 0x68）。
    串口：`WHO_AM_I = 0x74`；1 轮标定成功 **bias -24/21/24 LSB**，
    gyro noise 0.19 dps、acc noise 0.0035 g、200 samples、35.9°C；
    **轴向未测**（模块平放，78° off vertical，dot 0.213）；
    运行时 `bias auto-refreshed while idle` 生效（update #1~3）；`tilt=+0.21`。
    → 下一步：**模块 +Y 轴朝下竖直拿稳 → 按 RST**，日志应出现 `sword axis MEASURED`。
15. 技术文稿升 **V1.7**（新增 §6.7）。
16. **轴向符号修正（2026-12-14）**：用户竖直拿着时 `tilt=-1.00`。
    这是**正常的**：MPU6050 静止时加速度计输出的是**向上**，`tilt = L̂·ĝ`。
    用户的装法是 **+Y 朝剑尖（竖直向下）**，所以 L̂ 应取 **(0,-1,0)**；
    原 `SWORD_AXIS_Y=1` 等价于要求「+Y 朝上」，导致带符号门限永远不过、轴向永远测不到。
    → 已把 `SWORD_AXIS_Y` 改成 **-1.0f** 并重烧（用户不用翻装）。
    竖直向下时串口 tilt 应为 **+1.00**。
    另外我 RST 时板子正被拿着晃：3 轮都 `BOARD IS SHAKING`（4.54 / 5.52 / 4.35 dps），
    回落到 NVS 旧零偏 `-21/23/22`（boot #4 存的）。→ 标定时必须把板子放稳/拿稳。
    用户还挥了一下：`peak C=1.72`、`fire=1`（触发了一次云）。
17. 技术文稿升 **V1.8**（§6.7 补轴向符号结论）。
18. **轴向标定通过、商品模式生效**（21:35 日志）：
    - `sword axis loaded from NVS: (0.006, -0.996, 0.086)`
    - `bias loaded from NVS: -13 / 22 / 20  (recorded at boot #1, now #2, 35.0 C)`
    - **`factory calibration OK -- boot calibration skipped (the player does nothing)`**
    - `sword axis: MEASURED (0.006, -0.996, 0.086), mounting error 4.9 deg`
    - `tilt=+1.00` → 符号修正生效
    → **商品模式（玩家零操作）第一次真机跑通**。下一步：三招实测（刺/云/撩）。
19. 技术文稿升 **V1.9**。

**当前状态**：出厂标定完成（零偏+轴向都在 NVS），上电直接跳过标定；**下一步：三招手势实测**。

---

## 0.4 本次会话记录（2026-12-15）

1. **VS Code 跳转**：C/C++ 扩展已装但缺配置；`pio run -t compiledb` 生成
   `ESP32_S3/compile_commands.json`，两份 `c_cpp_properties.json` 指向它（详见 SWD-0028）。
2. 用户明确：**ESP32-S3 是唯一主线，ARM 仅参考**；四个算法文件不再要求与 ARM 逐字节一致。
3. 用户说明 MPU 在剑柄/十字、剑身轴线上，十字上方是电源芯片；确认沿轴位置不影响
   方向类算法，`tipv = ω×blade` 不需要力臂长度（见 §7.2 第 6 条）。
4. **姿态解算符号/命名重构**（用户批准）：
   - 加速度参考：`grav`/`ghat`/旧 `up` → `acc_lpf`/`up`（`up` 是加速度计静止方向，真实向上）
   - 剑身轴：`Lhat` → `blade`（柄→尖）；`acc_dyn_along_L` → `acc_dyn_along_blade`
   - `tilt = -dot(blade, up)`；`tipv = ω × blade`
   - `SWORD_AXIS_Y` → **+1**；NVS 轴向 magic `SWA1` → **`SWA2`**（旧记录自动失效）
   - 判定量等价；云的 `dir` 现在按真实 `up` 定义，左右效果可能和旧固件翻一下（撩/刺检测量不变）
   - 重编译 SUCCESS，Flash 9.2% (290785)、RAM 5.9% (19280)、源码 4260 行；已合并并烧录
5. **重新标定**（板竖直、+Y 朝下、静止）：1 轮通过；bias `-20/23/22 LSB`
   （gyro noise 1.09 dps、acc 0.0040 g、200 samples、39.1°C）；轴向
   `(0.0064, 0.9996, -0.0277)`、mounting error **1.6°**；`tilt=+1.00`。
   重启 boot #2 加载 `SWA2`，`factory calibration OK -- boot calibration skipped`。
   日志：`_backup\Sword\20261215-220752\boot-calib-2026-12-15.log`、`boot-skip-2026-12-15.log`
6. 三招实测仍待做（用户明确"三招不着急测试"）。

**当前状态**：符号/命名已理顺，商品模式重启验证通过；下一步三招手测。

---

## 0.5 本次会话记录（2026-12-19）

1. 用户买了一块 1.28 寸圆屏（**GC9A01，240×240，SPI，8 针方板**）。需注意：
   **蓝色 PCB 是方形，屏幕本身是圆形**（用户特意提醒"不要搞混"）。
   资料里同时混着 1.54 寸 ST7789V 8 针的文档，已确认实物是 1.28 寸 GC9A01 方板。
2. 用户要求用桌面两张图 `1052.jpg_wh860.jpg`、`1057.jpg_wh860.jpg` 试屏，
   选**独立屏幕 demo**：两张图每 3 秒轮播，不启动 IMU/灯带/音频；
   图片**居中裁 573×573 → 240×240**，水印保留。
3. 接线（用户确认按建议引脚；他负责接，我负责给表）：
   TFT `SCL=GPIO12, SDA(MOSI)=GPIO11, CS=GPIO10, DC=GPIO9, RES=GPIO8, BLK=GPIO7`，
   `VCC=3V3`、`GND=GND`。屏的 SDA/SCL 是 SPI 名字，不是 I2C。
4. 新增 BSP：`bsp_tft.c/.h`（只依赖 IDF 的 `esp_lcd` SPI panel IO；GC9A01 初始化序列
   取自 Espressif `esp_lcd_gc9a01` v2.0.4；按测试工程设置 BGR / X mirror / INVON；
   SPI 40MHz；整帧 240×240 RGB565 大端写入；先 memcpy 到 115200 B 内部 DMA 缓冲）。
5. 新增 `src/bsp/tft_images.c`：两张图各 115200 B，编进 Flash 只读数组。
   `main.c` 在 `TFT_DEMO_ENABLE=1` 时只跑 `tft_demo_loop()`，完全绕过 `app_init()`，
   因此不碰 NVS 里的标定。测完把宏改回 0 重烧即恢复原固件。
6. **一个构建坑**：PlatformIO + ESP-IDF 6.1 下，给主组件用 `EMBED_FILES` 会把生成的
   `.S` 交给 SCons 却找不到（`embedded_files.json` 为空），链接失败；改成
   `tft_images.c` 的 C 数组后通过（见 SWD-0032）。
7. 构建结果：
   - TFT demo（当时 `TFT_DEMO_ENABLE=1`）：SUCCESS，Flash 14.7% (462765 / 3145728)、
     RAM 5.3% (17260 / 327680)；合并 bin **528720 字节**，SHA256
     `0FBB77D90020CDDE914091A1A13DB325E50F96E835A396545DC2588AE9A22073`。
   - 正常固件（临时把宏改 0 编译验证）：SUCCESS，Flash 9.2% (290781 / 3145728)、
     RAM 5.9% (19280 / 327680)。
   - 源码（不含生成图片数据）25 个 `.c/.h` / 4833 行；源码函数 101 个。
8. **已烧录（17:46）**：COM4 上线后烧了合并 bin（528,720 B，哈希校验通过）。
   复位捕获日志：`GC9A01 240x240 ready: SCLK=12 MOSI=11 CS=10 DC=9 RST=8 BLK=7,
   SPI=40 MHz, MADCTL=0x48`，随后 `TFT demo: image 1/2` / `2/2` 每 3 秒循环。
   日志：`D:\My_Project\_backup\Sword\20261219-173049\tft-demo-boot-2026-12-19.log`。
   之后用户接屏上电实测 **OK**。
9. 改代码前备份：`D:\My_Project\_backup\Sword\20261219-173049\`（旧 12-15 的正常固件 bin 也在里面）。
10. **踩了一个大坑**：从 0x0 烧合并 bin 把 NVS 标定区（0x9000~0xF000）一起写成
    0xFF，读回确认 `NVS_ALL_FF=True`；12-15 的零偏/轴向记录被清。**已按日志重建**：
    `gyrobias` = `-20/23/22`、39°C、200 样本；`swordaxis` = `(0.0064,0.9996,-0.0277)`。
    重建日志 `tft-calib-restore-2026-12-19.log` 显示
    `CALIB RESTORE done: ... complete=1`、`CALIB RESTORE readback OK`。
    恢复后的 NVS 备份：`_backup\Sword\20261219-173049\nvs-calibrated-20261219.bin`。
    **之后只用 app-only 烧 0x10000**，不再从 0x0 烧合并 bin；见 SWD-0033。
11. 最终 demo 用 app-only 重烧（17:56），串口再次确认 TFT 初始化和轮播；读回 NVS
    仍有数据（`NON_FF_BYTES=503`）。MPU 现在没接，正常固件会报
    `MPU6050 init failed, rc=2`；标定记录已由 `calibration_complete()` 验证过。
    最终日志：`_backup\Sword\20261219-173049\tft-demo-final-2026-12-19.log`。
12. **用户实测屏幕 OK（18:09）**：接好屏上电后确认显示正常，TFT 台架验证完成。
   当时板子还停在 demo（`TFT_DEMO_ENABLE=1`）；随后用户选择集成，见 §0.6。

**当前状态（截至 0.5）**：TFT demo 已通过 app-only 烧录、串口验证，**用户接屏实测 OK**。
NVS 标定已恢复并备份，正常固件路径重新编译通过。

---

## 0.6 本次会话追加：屏幕接进正常固件（2026-12-19 18:15）

1. 用户实测屏幕 OK 后选择"把屏幕接进正常固件（保留 IMU/灯带）"。屏幕内容保持
   原先的两张图每 3 秒轮播，不跟动作联动。
2. 配置改为 `TFT_DEMO_ENABLE=0`、新增 **`TFT_SLIDESHOW_ENABLE=1`**：
   - 集成模式：正常固件 + 低优先级 `tft_task`（core 1, prio 2, stack 4096）；
   - 独立测屏：`TFT_DEMO_ENABLE=1`，绕过 `app_init`，只跑屏幕；
   - 两个都 0：完全关屏。
3. `main.c`：`tft_demo_loop()` 改为 `tft_task(void *)`，两种模式共用；集成模式在
   `app_init` **之前**创建任务（先占一块 115200 B DMA 帧缓冲，屏幕在 200 颗灯自检
   期间就亮着）。TFT 初始化失败只记错误、任务退出，不影响 IMU/灯带。
4. 集成构建：SUCCESS；Flash **17.8% (559941 / 3145728)**，RAM **6.0% (19692 / 327680)**；
   demo 单独构建仍为 14.7% / 5.3%，关屏正常固件为 9.2% / 5.9%。源码 25 个手写
   `.c/.h` / **4851 行**；函数 101 个。合并 bin **625,904 B**，SHA256
   `A8F6A43EF035DD00CA58BA5B92214BB2E430F5C896F6AD52E23863DB2493CD63`（**没有从 0x0 烧它**）。
5. 最终用 app-only 重烧 app（`0x10000`），串口确认同时运行：
   `tft: GC9A01 240x240 ready` → `TFT slideshow: image 1/2` → `ws2812: init ok` →
   `mpu6050: WHO_AM_I = 0x74` → `bias loaded -20/23/22` →
   `factory calibration OK -- boot calibration skipped` → `tasks started ... (imu 200Hz, led 62Hz)`。
   MPU 已接回，**NVS 恢复的零偏/轴向已通过正常固件验证**；`tilt=+0.87`、`bias auto-refreshed while idle`
   也在跑。最终日志：`_backup\Sword\20261219-181415\tft-integrated-final-2026-12-19.log`。
6. 当前板子运行的是**正常固件 + TFT 轮播**（不是独立 demo）；NVS 保留。
   集成后的屏幕画面沿用同一套已实测 OK 的驱动/图片，串口 TFT 任务正常；
   是否一眼确认集成画面由用户复核。

---

## 1 项目一句话

**青莲剑宗·光剑**：一把能用「刺 / 云 / 撩」三个动作触发灯效的实体光剑。
传感器 200Hz 采样，用重力当绝对参考系把陀螺和加速度分解成三份正交能量做判定。
V1 已从 STM32F103C8T6 迁到 ESP32-S3-N16R8。

- 工作目录：`D:\My_Project\Sword`
- STM32 版：`ARM\Sword\`（**已暂停，保持可编译状态，不要改**）
- ESP32 版：`ESP32_S3\`（当前主线）
- 记忆库：`D:\My_Project\_memory\`

---

## 2 用户的硬性规则（违反就是错）

### 2.1 ★ 改代码前必须备份（铁律 SWD-0015）

原话：**"只要改动代码前都要做备份（把这条硬规则写进记忆第一条，必须执行）"**

```
D:\My_Project\_backup\Sword\<YYYYMMDD-HHMMSS>\
```

复制要改的文件整份过去，确认非空、核对 hash，**然后才动手**。
新建文件不算改动已有代码，但改已有文件必须先备份。

### 2.2 分层

- `app/` 业务层**不许**出现 `esp_*` / `gpio` / `rmt` / `i2c` / `nvs_` / `HAL_` / `freertos/` / `ESP_LOG` / `spiffs`
- 硬件操作一律走 BSP
- 日志走 `bsp_log.h`，时间走 `bsp_time.h`

每次改完要**自己审计一遍**（命令见第 11 节）。

### 2.3 算法层与 ARM 的关系

**ESP32-S3 是唯一主线，ARM 版只是借鉴参考（2026-12-15 用户明确）。**
四个算法文件初始从 ARM 拷贝，但**不再要求逐字节一致**：`app_imu.c` / `app_gesture.c`
已于 2026-12-15 符号/命名重构时独立修改；`app_light.c` / `app_event.c` 目前仍与 ARM 相同。
改前照常备份，改后更新技术文稿和 `Shared DataBase\固件与算法共识.md`。

### 2.4 收工要写记忆

新坑 → `_memory/pitfalls/sword/SWD-XXXX-*.md` → `python tools/mem.py index`

---

## 3 用户的沟通偏好

| 他要什么 | 具体表现 |
|---|---|
| **工程直给** | 不要客套和铺垫，直接给结论和数字 |
| **要证据** | "我查过了"不够，要给实测数据、日志、仿真结果 |
| **要原理** | 他会追问"为什么"，讲清楚机制而不是只给结论 |
| **承认错误** | 我编造过数据，被发现后坦白反而更好 |
| **不要擅自扩范围** | 他说"暂时放一放"就真的别碰 |
| 中文回答 | 术语可以英文，但行文中文 |

**他讨厌的**：只讲结论不讲原因、把不确定性说得像确定、未经要求的大改。

---

## 4 他说过、但容易被压缩掉的话

这些是原话或原意，压缩后最容易丢：

1. **"目前只焊接了一颗灯珠，我们就用一颗灯珠来测试"**
   → 灯效方案要能在单颗灯上看懂（已用「取最大值合并 + 时间包络」解决）

2. **"那三个动作，就用顺序123的语音吧"**
   → 刺=1、云=2、撩=3（`SFX_TRACK_*`）

3. **"等我测试完成了再加"**（指 README 目录树/进度表）→ 后来已更新

4. **"STM32系列就暂时先放一放"** → 不要再去改 `ARM\`，但也不要删

5. **"JQ8900在ESP32上暂时就不用了吧"**
   → 音频改成空实现 `bsp_audio.c`，接口保留，以后换 I2S 只改这一个文件

6. **"我目前还是买的成品最小开发板ESP32-S3-N16R8"** → 不是裸模组

7. **"板子我还没买，下周才能到货"** → 一切都要**先能编译、能验证**，不能等他测

8. **"我们还是手动竖直先校准再试"** → 竖直一次同时完成零偏 + 轴向标定

9. **"W25Q64之类的EEProm芯片"** → 术语误用。W25Q64 是 **SPI NOR Flash，不是 EEPROM**，
   擦写单位 4KB、寿命 10 万次。已在技术文稿 §2.3 澄清

10. **"我会经常压缩对话省上下文，这个操作会导致你有些细节不清楚"**
    → 所以才有这份文件

11. **"既然现在有 12.9 的空间，为什么不能把加速度和陀螺仪的标定数据直接存起来呢？"**
    → 已经在存了（NVS `gyrobias` / `swordaxis`）。空间从来不是限制，
       标定数据一共 44 字节。限制是**物理漂移**：陀螺零偏随温度变，
       加速度零偏根本不用校准。详见技术文稿 §4.4

12. **"我这个剑未来是要作为商品售卖的，总不可能每一次玩家用户拿到了，
    开机还要自己傻乎乎的做一遍校准吧？他们还有可能做不对"**
    → **产品级需求，优先级最高。** 设计前提从「开发者调试」变成「面向玩家」。
       解决：工厂标定 L̂（永久）+ 零偏工厂标定 + 运行时自动跟踪；
       已标定则跳过开机标定，玩家零操作。详见技术文稿 §4.5
    → 以后任何新功能都要先问一句「玩家需不需要操作？会不会做错？」

13. **"灯珠只点亮三颗，就是首尾和中间的那一颗"** → 台架探灯：LED0 红 / LED99 绿 / LED199 蓝
14. **"自检灯珠给我搞一个流水灯自检，我也玩一下"** → `WS2812_PROBE_FLOW_ENABLE`：6 颗尾迹、20ms/步、红→绿→蓝循环
15. **"MPU6050 是之前的，资料什么的都在文件夹里面，f103 不是用过吗？你自己回去看"**
    → 去读了 `Problems\问题记录.md` 第三节 + ARM 代码：F103 用 I2C1（PB6/PB7/400k），
      老模块 `WHO_AM_I=0x74`，VCC 3.3V，AD0→GND
16. **"如果你的逻辑很难改，我就直接安装的时候，翻一下就好了，不要再麻烦了"**
    → 其实只改了 `SWORD_AXIS_Y` 一行（+1 → -1），不用翻装
17. **"有没有一种可能，我现在就是 y 轴向下的呢？之前是不对的，现在才是对的呢？"**
    → 用户是对的：加速度计静止输出向上，`tilt=-1` 正是 +Y 朝下。我先前判反了
18. **"我们不一定要和arm版本保持绝对一致，我就是要基于ESP32-S3重新开发，arm版本只是借鉴参考"**
    → 2026-12-15 解除四算法文件逐字节同步约束（见 §2.3 / 第 5 节）
19. **"我们的MPU6050是安装在剑柄的位置……整体PCB是一个十字，十字往下是MPU6050，十字往上是电源……"**
    → MPU 在剑柄/十字中心偏下、沿剑身轴线。沿轴移动传感器不影响 `L̂` 方向和 `tipv`（没有杠杆臂基准），见 §7.2 第 6 条
20. **"先理顺吧，然后你说开始，我就把MPU6050竖起来开始标定。三招不着急测试。"**
    → 2026-12-15 先做符号/命名重构再标定；三招实测后置
21. **"这个屏幕的开发板是方的，但是显示屏是圆形的阿，不要搞混了"**
    → 1.28 寸 GC9A01：方形蓝色 PCB + 圆形 240×240 屏幕；不要按方屏/ST7789 处理

---

## 5 关键决策链（含日期与理由）

| 日期 | 决策 | 理由 | 记录 |
|---|---|---|---|
| 11-05 | 分层：app / bsp / 硬件 | 以后要换芯片，业务逻辑不能绑死 | SWD-0013 |
| 11-05 | 中断只置标志，运算放主循环 | 为以后上 RTOS 做准备 | SWD-0014 |
| 11-14 | 加速度不扣零偏 | 重力是唯一绝对参考系，扣了就没了 | SWD-0016 |
| 11-14 | 改代码前必须备份 | 用户硬规则 | SWD-0015 |
| 12-06 | 迁到 ESP32-S3 | Keil 编不了 Xtensa；需要 printf 和更大 RAM | 技术文稿 §1 |
| 12-06 | 不用 Keil，用 PlatformIO + ESP-IDF | 同上，已装好并验证 | — |
| 12-06 | 四个算法文件原样拷贝 | 三招手感不能变 | 技术文稿 §3.3 |
| 12-06 | FreeRTOS tick 提到 1000Hz | 默认 100Hz 下 `pdMS_TO_TICKS(5)` = 0，200Hz 采样静默失效 | SWD-0021 |
| 12-06 | 零偏**每次上电**标定（不存 Flash 用一辈子） | MEMS 零偏随温度/上电漂移 | SWD-0022 |
| 12-06 | 标定加运动检测（陀螺+加速度双判据+幅值） | 原实现会采到运动，静默产生错误零偏 | SWD-0022 |
| 12-06 | 加速度零偏**不校准** | `acc_dyn` 是差值，零偏精确抵消 | 技术文稿 §4.2 |
| 12-06 | 剑身轴向 L̂ 自动标定（竖直姿态） | 轴向误差比零偏敏感约 100 倍；平放信息量不足 | SWD-0023 |
| 12-06 | 标定用灯语（红→绿/黄/红闪） | 不用串口也能判断状态 | 技术文稿 §4.1.6 |
| 12-06 | 存储分 NVS（小）+ SPIFFS（大） | NVS 适合频繁小写且有磨损均衡；大字库放 SPIFFS | 技术文稿 §5 |
| 12-06 | 存储接口带 magic 版本化 | 结构体改版后旧数据会静默变成垃圾 | 技术文稿 §5.4 |
| 12-06 | 技术文稿用 Markdown 母本 + md2docx 导出 | 每天更新，不想维护两份 | `tools/md2docx.py` |
| 12-06 | 标定数据都存 NVS：陀螺零偏当**兜底**、剑身轴向当**主用值** | 空间不是限制（共 44 字节），限制是物理漂移 | 技术文稿 §4.4 |
| 12-06 | 加速度零偏**不存** | 没有东西可存 —— 本来就不校准 | 技术文稿 §4.4 |
| 12-06 | 加 NVS 启动计数器 `boot_count` | 让"兜底值有多旧"可见，一减就知道隔了多少次启动 | 技术文稿 §4.4.3 |
| 12-06 | W25Q64 澄清为 SPI NOR Flash 非 EEPROM | 擦写单位 4KB、寿命 10 万次；标定值必须走 NVS | SWD-0024 |
| 12-06 | **商品模式：校准归属重新划分** | 卖出去的剑不能要求玩家校准，且玩家会做错 | 技术文稿 §4.5 |
| 12-06 | 剑身轴向 L̂ = **工厂产线**标定，永久 | 它是机械安装量，焊接后就固定 | 技术文稿 §4.5.1 |
| 12-06 | **运行时零偏自动跟踪**：静止 2 秒用均值整段替换 | 玩家零操作；瞬时偏离判据比方差判据更可靠（能抓匀速转动） | 技术文稿 §4.5.2 |
| 12-06 | 已标定则**跳过开机标定**，绿灯 150ms 直接待机 | 商品体验 | 技术文稿 §4.5.3 |
| 12-14 | 灯珠参数对齐硬件：200 颗、亮度 35、LINEAR | 灯带到货；200 颗 255 是 12A | 技术文稿 §6.5 |
| 12-14 | 台架两模式：PROBE3 三颗 / PROBE_FLOW 流水灯 | 首次上电不能全亮；供自检用 | 技术文稿 §6.5/§6.6 |
| 12-14 | `SWORD_AXIS_Y` +1 → **-1**（+Y 朝剑尖） | 加速度计静止输出向上；原符号让门限永远不过 | 技术文稿 §6.7 / SWD-0027 |
| 12-14 | 正常固件已烧，轴向 + 零偏都在 NVS，重启跳过标定 | 商品模式真机验证 | 技术文稿 §6.7 |
| 12-15 | **ESP32-S3 确立为唯一主线；ARM 仅参考，解除四算法文件逐字节一致约束** | 用户原话"我就是要基于 ESP32-S3 重新开发，ARM 版本只是借鉴参考" | — |
| 12-15 | **姿态解算符号/命名重构**：`blade`/`up`、`tilt=-dot(blade,up)`、`tipv=ω×blade`；`SWORD_AXIS_Y=+1`；NVS 轴向 `SWA1`→`SWA2`；重新标定 | 用户要求"先理顺"；消除 `L̂`/`ghat` 与实际方向相反的隐患 | 技术文稿 §6.8 |
| 12-19 | **TFT 圆屏台架**：1.28 寸 GC9A01（方形 PCB + 圆形屏）、SPI2、GPIO7~12；独立屏幕 demo，两张图 3 秒轮播，3.3V 供电 | 用户想先试屏；先用独立 demo，不碰 IMU/灯带/NVS 标定 | 技术文稿 §6.9 / README §9 |
| 12-19 晚 | **TFT 集成进正常固件**：新增 `TFT_SLIDESHOW_ENABLE=1`，`tft_task` prio 2 与 IMU/LED 并行；`TFT_DEMO_ENABLE=0` | 用户测试 OK 后选"保留 IMU/灯带，再加显示"；不跟动作联动 | 技术文稿 §6.11 / README §9 |

---

## 6 当前状态快照（2026-12-19 18:16）

### 6.1 ESP32 版

```
编译：SUCCESS，零编译 warning；三种模式都编过
当前（集成：TFT_DEMO_ENABLE=0, TFT_SLIDESHOW_ENABLE=1）
  Flash 17.8% (559941 / 3145728)  RAM 6.0% (19692 / 327680)
  + 运行时 115200 B 内部 DMA 帧缓冲（不在静态 RAM 数字里）
独立测屏（TFT_DEMO_ENABLE=1）  Flash 14.7% (462853 / 3145728)  RAM 5.3% (17260 / 327680)
关屏正常固件（两宏都 0）       Flash 9.2% (290781 / 3145728)  RAM 5.9% (19280 / 327680)
源码  25 个手写 .c/.h / 4851 行（另有生成图片数据 tft_images.c 14416 行 / 230400 B）
函数  101 个（源码定义扫描，含 static）
固件  bin\sword_s3_firmware_16MB.bin（当前集成固件；合并 bin **不要从 0x0 烧已标定板**，625,904 字节）
      SHA256 A8F6A43EF035DD00CA58BA5B92214BB2E430F5C896F6AD52E23863DB2493CD63
      当前板子用 app-only 烧的 app（0x10000），NVS 保留
      旧正常固件 bin 备份：_backup\Sword\20261219-173049\bin\sword_s3_firmware_16MB.bin
```

**硬件已到**：ESP32-S3 成品最小系统板 + 200 颗/米 5V 灯带 + F103 老 MPU6050 模块（12-14）
**已验证**：编译、分层审计；
烧录（COM4/CH343）、PSRAM 8MB / Flash 16MB、探灯三颗亮、流水灯自检、
**MPU6050 通（WHO_AM_I=0x74）**、12-15 重标零偏 `-20/23/22`、
**轴向标定成功 `(0.0064,0.9996,-0.0277)` 误差 1.6°**、**重启走 `factory calibration OK -- boot calibration skipped`**、tilt=+1.00；
符号已统一为 `blade`（柄→尖）/`up`（真实向上），NVS magic `SWA2`
**未验证**：三招（刺/云/撩）系统实测、200 颗整条全亮灯效、电量/按键/音频
**屏幕（12-19）**：用户接屏实测 OK；已集成进正常固件，串口确认 TFT 初始化 + 3 秒轮播
与 WS2812/MPU/NVS 标定加载同时运行。接线见 README §9。

### 6.2 待办优先级

0. **已完成**：串口 → 烧录 → 探灯 → 流水灯 → MPU6050 零偏 → 轴向 → 商品模式跳过标定 → **符号/命名重构 + 重标（12-15）**；**TFT 驱动/图片编译、台架实测 OK（12-19）**；**TFT 集成进正常固件（12-19 晚）**；**NVS 标定恢复并在正常固件验证 factory calibration skip**
1. **三招实测**（刺/云/撩；用户此前说暂缓）
2. 按实测 `peak` 数据重定阈值（替代手调）
3. 音频（建议 I2S + MAX98357A）
4. 字库 / 动作库 / 动画素材
5. PCB 布局（屏幕与 W25Q256 已进 P4 原理图；板级布局/屏幕机械位置待定）
6. 灯效 22 段 vs 200 段（需拍板是否改 `app_light.c`；2026-12-15 起已不受 ARM 同步约束）

---

## 7 踩坑索引

### 7.1 记忆库里有编号的（`_memory/INDEX.md`）

| 编号 | 一句话 |
|---|---|
| SWD-0015 | ★ 改代码前必须备份（铁律） |
| SWD-0016 | 加速度绝对不扣零偏 |
| SWD-0021 | IDF 6.x FreeRTOS tick 默认 100Hz，`pdMS_TO_TICKS(5)` = 0 |
| SWD-0022 | MEMS 零偏不能存一次了事；标定必须做运动检测 |
| SWD-0023 | 剑身轴向只能竖直标定，平放信息量不足 |
| SWD-0024 | W25Q64 是 SPI NOR 不是 EEPROM |
| SWD-0025 | PowerShell 5.1 `Get-Content` 默认编码读 UTF-8 会吞换行、少算行数 |
| SWD-0026 | 200 颗灯带首次上电不能全亮；用探灯模式只点 3 颗 |
| SWD-0027 | 加速度计静止输出「向上」；2026-12-15 已统一为 `blade`/`up`、`SWORD_AXIS_Y=+1`、NVS `SWA2`（旧 `-1`/`SWA1` 作废） |
| SWD-0028 | VS Code 跳转失败：要用 `pio run -t compiledb` 生成的 `ESP32_S3/compile_commands.json`，不是 `.pio/build` 里那份 |
| SWD-0032 | PlatformIO + ESP-IDF 6.1 主组件 `EMBED_FILES` 生成 `.S` 后 SCons 找不到；2026-12-19 TFT 图片改成 C 数组解决 |
| SWD-0033 | 从 0x0 烧合并 bin 会把 NVS（0x9000）标定区写成 0xFF；已有标定的板子只烧 app 到 0x10000 |

### 7.2 没进记忆库但必须记住的

1. **`partitions.csv` 必须是纯 ASCII**
   PlatformIO 用系统 locale（中文 Windows = GBK）解析，中文注释直接
   `UnicodeDecodeError` 构建失败。

2. **改 `sdkconfig.defaults` 或 `partitions.csv` 后要删生成的 sdkconfig**
   `sdkconfig.esp32-s3-devkitc-1`，否则不重新生成。

3. **IDF 6.x 改名**
   `components/newlib` → `components/esp_libc`
   `CONFIG_NEWLIB_NANO_FORMAT` → `CONFIG_LIBC_NEWLIB_NANO_FORMAT`
   后者开着时 `%f` 输出空字符串，且**写错符号名不报错**。

4. **两个任务必须同核**
   `app_event` 是无锁 SPSC 环形缓冲，跨核会坏。要跨核先换 `xQueue`。

5. **ESP32-S3 片内无 Flash**
   16MB 在 WROOM-1 模组封装内，走专用 SPI0/1。外挂 W25Q64 是另一颗芯片。

6. **IMU 在剑柄/十字的位置不改变方向类基准**（2026-12-15）
   - `blade` 是**方向**（安装朝向），不是位置/力臂；沿剑身轴线移动传感器不改变方向。
     `SWORD_AXIS_*`、tilt 基准、NVS 轴向标定不用因此改；换芯片/换装配角度才要重标。
   - `tipv = ω × blade` 用单位向量 = 剑尖线速度 ÷ 剑长；只用方向占比，算法里**没有剑长/杠杆臂**。
     要真实 m/s 才需要传感器到剑尖的距离。
   - MPU 靠手/转轴更好：转动产生的加速度更小，重力低通更干净；陀螺角速度与安装位置无关。
   - **符号约定已于 2026-12-15 理顺**：`blade` = 柄→尖、`up` = 加速度计静止方向（朝上）、
     `tilt = -dot(blade, up)`（+1 剑尖朝下）、`tipv = ω × blade`；`SWORD_AXIS_Y=+1`，NVS `SWA2`。
     `tilt=+1.00` 已实测；撩的上下方向尚未做系统手势实测。

---

## 8 不要做的事

- ❌ 不要改 `ARM\` 下的代码（用户明确说暂停）
- ❌ 不要把「与 ARM 逐字节一致」当约束（2026-12-15 解除）；ESP32 算法层可独立改，改完记录
- ❌ 不要给加速度扣零偏
- ❌ 不要试图用 Keil 编 ESP32
- ❌ 不要在 `partitions.csv` 写中文
- ❌ 不要在 `app/` 里 includes `esp_*` / `nvs_` / `freertos`
- ❌ 不要编造数据（见第 12 节）
- ❌ 不要未经要求就大改理论方案（先给理由再动手）
- ❌ 已标定的板子不要从 0x0 烧合并 bin（会清 NVS）；只烧 app 到 0x10000（SWD-0033）

---

## 9 文件地图

```
D:\My_Project\
├── Sword\
│   ├── ARM\               STM32 版（暂停）
│   ├── ESP32_S3\          ★ 当前主线
│   │   ├── src\
│   │   │   ├── main.c           平台层：IMU/LED 任务 + 可选 TFT 轮播任务
│   │   │   ├── bsp\             驱动：time / ws2812 / mpu6050 / storage / audio / tft
│   │   │   │   └── tft_images.c  两张 240×240 RGB565 图片（自动生成）
│   │   │   └── app\             业务：imu / gesture / light / event / sword
│   │   ├── include\bsp, app\    头文件
│   │   ├── docs\
│   │   │   ├── index.html                    ★ 工程结构手册（人看）
│   │   │   ├── ESP32-S3-V1-技术文稿.md       ★ 技术文稿母本
│   │   │   ├── ESP32-S3-V1-技术文稿.docx     ★ 导出的 Word
│   │   │   ├── AI-上下文恢复.md              ★ 本文件
│   │   │   ├── AI-交接-2026-12-14.md         ★ 本次会话交接单（先读）
│   │   │   ├── tft_crop_01_240.png           屏幕测试图片 1 的裁切预览
│   │   │   └── tft_crop_02_240.png           屏幕测试图片 2 的裁切预览
│   │   ├── tools\md2docx.py      MD → docx
│   │   ├── partitions.csv        分区表（纯 ASCII！）
│   │   ├── sdkconfig.defaults    硬件配置
│   │   ├── platformio.ini
│   │   └── bin\sword_s3_firmware_16MB.bin
│   ├── 硬件资料\          数据手册（含 ESP32-S3-N16R8 规格书、MPU6050 手册）
│   │   └── ESP32-S3开发板-GPIO48位置.png   板子引脚标注（GPIO48 在 47/45 之间）
│   ├── PCB\              空（还没设计）
│   └── AGENTS.md
├── _backup\Sword\<时间戳>\  备份
└── _memory\               记忆库
```

---

## 10 关键配置位置

| 我想改 | 改哪 |
|---|---|
| 灯珠数量 / 布局 | `bsp_config.h` → `WS2812_LAYOUT` / `WS2812_LED_NUM` |
| 灯带 GPIO | `bsp_config.h` → `WS2812_GPIO`（默认 48） |
| IMU 引脚 | `bsp_config.h` → `IMU_I2C_SDA_GPIO` / `SCL_GPIO`（默认 4 / 5） |
| 三招灵敏度 | `bsp_config.h` 第四节 |
| 标定策略 | `bsp_config.h` → `IMU_CALIB_POLICY` / `RETRY` / `MAX_STD_DPS` / `MAX_ACC_STD_G` |
| 是否要求竖直 | `bsp_config.h` → `IMU_CALIB_REQUIRE_VERTICAL` |
| 轴向自动标定 | `bsp_config.h` → `SWORD_AXIS_AUTOCAL` |
| 灯语开关 | `bsp_config.h` → `IMU_CALIB_LED_HINT` |
| 任务优先级 / 绑核 | `src/main.c` 顶部宏 |
| TFT 模式 / 引脚 / 方向 | `bsp_config.h` 第 2.5 节：`TFT_DEMO_ENABLE` / `TFT_SLIDESHOW_ENABLE` / `TFT_PIN_*` / `TFT_MADCTL` / `TFT_INVERT_COLORS` |
| 分区大小 | `partitions.csv`（纯 ASCII） |
| Flash / PSRAM / tick | `sdkconfig.defaults` |

---

## 11 常用命令

```powershell
$env:PIP_CONFIG_FILE = "$env:TEMP\pip-mirror.ini"
$pio = "C:\Users\CD\.platformio\penv\Scripts\pio.exe"
$py  = "C:\Users\CD\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe"

# 编译
& $pio run -d "D:\My_Project\Sword\ESP32_S3"

# 烧写（板子插上）
& $pio run -d "D:\My_Project\Sword\ESP32_S3" -t upload

# 已有标定的板子升级：只烧 app，别烧整包
& "C:\Users\CD\.platformio\packages\tool-esptool\esptool.exe" `
  --chip esp32s3 --port COM4 --baud 460800 `
  --before default-reset --after hard-reset `
  write-flash 0x10000 "D:\My_Project\Sword\ESP32_S3\.pio\build\esp32-s3-devkitc-1\firmware.bin"

# 备份 NVS（标定区 0x9000，24KB）
& "C:\Users\CD\.platformio\packages\tool-esptool\esptool.exe" `
  --chip esp32s3 --port COM4 read-flash 0x9000 0x6000 "D:\My_Project\Sword\ESP32_S3\bin\nvs.bin"

# 串口
& $pio device monitor -d "D:\My_Project\Sword\ESP32_S3"

# 生成 VS Code IntelliSense 的编译数据库（新增/删除源文件后重跑）
& $pio run -d "D:\My_Project\Sword\ESP32_S3" -t compiledb

# 合并 bin（改了代码之后必做）
$b = "D:\My_Project\Sword\ESP32_S3\.pio\build\esp32-s3-devkitc-1"
& "C:\Users\CD\.platformio\packages\tool-esptool\esptool.exe" --chip esp32s3 merge-bin `
  -o "D:\My_Project\Sword\ESP32_S3\bin\sword_s3_firmware_16MB.bin" `
  --flash-mode dio --flash-freq 80m --flash-size 16MB `
  0x0 "$b\bootloader.bin" 0x8000 "$b\partitions.bin" 0x10000 "$b\firmware.bin"

# 技术文稿导出 Word
cd "D:\My_Project\Sword\ESP32_S3"
& $py "tools\md2docx.py" "docs\ESP32-S3-V1-技术文稿.md" "docs\ESP32-S3-V1-技术文稿.docx"

# 记忆库
cd "D:\My_Project\_memory"
& $py tools\mem.py check
& $py tools\mem.py index
```

### 分层审计（每次改完跑）

```powershell
$bad=@('esp_','gpio_','rmt_','i2c_','HAL_','nvs_','driver/','freertos/','xTask','ESP_LOG','spiffs')
foreach($p in $bad){
  if(Select-String -Path "D:\My_Project\Sword\ESP32_S3\src\app\*.c" -Pattern $p -SimpleMatch -ErrorAction SilentlyContinue){ "命中 $p" }
}
```

### 算法层哈希校验

```powershell
foreach($k in @("app_imu.c","app_gesture.c","app_light.c","app_event.c")){
  $a=(Get-FileHash "D:\My_Project\Sword\ARM\Sword\Core\Src\app\$k").Hash
  $b=(Get-FileHash "D:\My_Project\Sword\ESP32_S3\src\app\$k").Hash
  "{0}  {1}" -f $(if($a -eq $b){"identical"}else{"CHANGED!"}), $k
}
```

---

## 12 我犯过的错（自我提醒）

这些是我在本次项目里真实犯过的，别再犯：

| 错误 | 后果 | 教训 |
|---|---|---|
| 手数函数个数说 55 个 | 实际 56 | **数字要从代码里数，不要凭印象** |
| 用 `Get-ChildItem -Include *.c,*.h` 统计行数 | `-Include` 没生效，把 `.bin` 二进制和 `sdkconfig` 都算进去，报「28 文件 / 8509 行」，真实是 21 文件 / 2288 行 | PowerShell 的 `-Include` 要配合通配路径才可靠，改用 `Where-Object { $_.Extension -in ... }` |
| 写 Python 仿真时坐标系设错 | 把「平放」设成了竖直，跑出来结论是反的 | **仿真结果不符合物理直觉时，先怀疑自己的坐标系**，重写后再用 |
| `partitions.csv` 写中文注释 | PlatformIO GBK 解码失败，构建中断 | 这个文件必须纯 ASCII |
| 分两次统计导致 HTML 数字过期 | 文档说 55 个函数、28 文件 | 改完文档要**重新从源头数一遍** |
| 用 PowerShell `Get-Content` 默认编码数中文源码行数 | UTF-8 被当 GBK 解，**换行被吞**，少算约 200 行（报 3874，真值 4061@12-12） | PowerShell 5.1 读 UTF-8 文件要加 `-Encoding UTF8`；拿不准就用 python 的 `splitlines()` 数 |
| `app_sword.c` 里直接用 `ESP_LOGI` | 违反自己声明的分层规则，被自己的审计抓到 | 加 `bsp_log.h` 收口 |
| 把 `tilt=-1.00` 判成"拿反了"（12-14） | 让用户白翻一次；用户反问"有没有可能现在才是 +Y 朝下"才对 | **加速度计静止输出向上**；12-15 后统一为 `blade`/`up`、`SWORD_AXIS_Y=+1`、`tilt=-dot(blade,up)`；看符号先想清坐标系 |
| 说"竖直标定要 +Y 朝上"（12-14 第一次） | 与最终装法相反 | 结论以实测日志 + 用户装法为准，别口头推断 |
| 用合并 bin 从 0x0 给已标定板子烧 TFT demo（12-19） | 0x9000 的 NVS 被 0xFF 覆盖，12-15 零偏/轴向标定丢失；靠日志重建并恢复 | 升级前先读 NVS 备份；已标定板只烧 app 到 0x10000（SWD-0033） |

**基调**：用户会验证我说的东西。宁可说"我不确定"，也不要编一个看起来合理的数字。
