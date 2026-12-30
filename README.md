# STM32F103C8T6 简易多波形发生器（Proteus + Keil C）

本工程是一个可直接打开、编译和仿真的 Demo：

- **MCU**：STM32F103C8T6（Keil 目标 STM32F103C8；Proteus 模型 STM32F103C8，LQFP-48）
- **波形**：正弦波（256 点正弦表查表）、方波、三角波、锯齿波
- **DAC**：DAC0832，8 bit 并行，VREF = **+5.12 V**（1 LSB = 20 mV）
- **模拟输出级**：AD820P 两级运放，I/V 转换 + 单位增益反相，输出正极性 `0.00…5.00 V`
- **显示**：AMPIRE128X64（KS0108 双控制器），128×64 点阵
- **交互**：4×4 矩阵键盘（16 个功能/数字键）+ 独立 RESET 键
- **频率**：8…1000 Hz 整数可调（覆盖要求的 8…512 Hz，并支持 677 Hz 等测试点）

完整测试报告：[Docs/STM32波形发生器_Proteus仿真测试报告.docx](Docs/STM32波形发生器_Proteus仿真测试报告.docx)

## 1. 交付文件

| 路径 | 说明 |
|---|---|
| `Stm32_WaveGen.pdsprj` | 最终 Proteus 8.16 原生工程，已嵌入正式 HEX，可直接运行 |
| `Stm32_WaveGen.uvprojx` | 最终 Keil MDK 工程（ARM Compiler 5.06u6，C99，-O2） |
| `Core/Src`, `Core/Inc`, `CMSIS/` | 完整 C 源码、头文件、启动文件与 CMSIS |
| `Objects/Stm32_WaveGen.hex` | 正式固件（Intel HEX） |
| `Hardware/Stm32_WaveGen_schematic.png` | Proteus 原理图整页截图 |
| `Hardware/ui_flow_collage.png`, `Hardware/ui/` | Proteus 原生运行时的 LCD 关键界面截图（已转正） |
| `Hardware/waveforms_overview.png` | 四种波形的实测 DAC 采样重构波形 |
| `Tests/` | 28 例频率测试、16 例 DAC 波形/峰压测试、4 例 UI 状态机注入测试、8 组真实按钮键盘回归及原始数据 |
| `Tests/bin/` | 各类验证专用 HEX（固定测试向量或 UI 键值注入；不改变正式固件） |
| `Hardware/keypad_matrix/`、`Hardware/keypad_matrix_regression.png` | 正式固件上真实按下原理图按钮的 23 张 LCD 证据截图与汇总图 |
| `scripts/` | 原理图生成、数据表生成、测试/绘图/报告生成脚本（开发用） |

## 2. 快速运行

### Proteus

1. 用 **Proteus 8.16** 打开 [Stm32_WaveGen.pdsprj](Stm32_WaveGen.pdsprj)。工程内 MCU `U1` 的 Program File 已指向 `Objects/Stm32_WaveGen.hex`；若把整个目录移动到了别处，请双击 U1，将 Program File 重新指向新位置的该 HEX。
2. U1 属性应为：`OSC = 72MHz`、`CLOCK_SCALE = Off`。这是 Proteus VSM 模型用于匹配固件所配置的 72 MHz 系统时钟；原理图中的物理晶振 Y1 仍为 8 MHz。U1 的隐藏属性中保存了固件路径。
3. 点击运行（F12）。LCD 显示选择界面（原理图中 LCD 因布局旋转了 90°，屏幕文字需顺时针旋转 90°阅读；测试截图已转正）：

```
WAVE GENERATOR
SELECT WAVEFORM
SIN SQR TRI SAW
PRESS A WAVE KEY
```

4. 交互顺序：**按 SIN/SQR/TRI/SAW 选择波形 → 数字/小数点输入峰压 → ENT → 输入频率 → ENT → 再按 ENT 确认输出**。
   - 峰压范围 `0.00–5.00 V`，步进 `0.02 V`；输入示例：`1.20`、`5.00`、`0.02`。
   - 频率范围 `8–1000 Hz` 整数；输入示例：`8`、`471`、`677`、`1000`。
   - 出错时显示 `WRONG INPUT` 与 `VALUE CLEARED` 或 `FREQ CLEARED`，输入缓冲区自动清空并留在当前参数重输。
   - 任意时刻按 **RESET**（SW17）立即停止波形输出、DAC 回到 0 V 并回到选择界面。Demo **没有 BACK 键或历史记录**。
5. 由于 64 kHz 定时中断在 Proteus VSM 中开销较大，输出运行后仿真会明显变慢；这是模型开销，不影响真实单片机的 72 MHz 执行。

### Keil

打开 [Stm32_WaveGen.uvprojx](Stm32_WaveGen.uvprojx) 后 Rebuild（F7）。工程自带 CMSIS 头文件、启动文件和系统时钟文件，无外部绝对包含路径依赖。最终构建结果：**0 Error(s), 0 Warning(s)**，Hex 输出在 `Objects/Stm32_WaveGen.hex`。

## 3. 按键与引脚

4×4 矩阵（PA8～PA11 行，PB13～PB15/PC13 列，内部上拉；行扫描低有效）：

|  | 列 0 | 列 1 | 列 2 | 列 3 |
|---|---|---|---|---|
| 行 0 | `1` | `2` | `3` | **SIN** |
| 行 1 | `4` | `5` | `6` | **SQR** |
| 行 2 | `7` | `8` | `9` | **TRI** |
| 行 3 | `0` | `.` | **ENT** | **SAW** |

独立 `SW17 (RESET)` 接 PC14 与 GND，内部上拉。`ENT` 用于确认当前数字、确认输出；RUN 状态仅响应 RESET。

| MCU 引脚 | 连接 | MCU 引脚 | 连接 |
|---|---|---|---|
| PA0～PA7 | LCD DB0～DB7 | PA8～PA11 | 键盘行 R0～R3 |
| PB0～PB7 | DAC0832 D0～D7 | PB8～PB12 | LCD RS、RW、E、/CS1、/CS2 |
| PB13～PB15 | 键盘列 C0～C2 | PC13_RTC | 键盘列 C3 |
| PC14 | RESET 键（内部上拉） | PD0/PD1 | 8 MHz 晶振 XI/XO |
| PB2/BOOT1 | 10 kΩ 下拉 R7 | BOOT0 | 直接接地 |
| PA13/PA14 | 保持 SWD 调试功能 | VDD/VDDA/VBAT | 3.3 V；VSS/VSSA 接地 |

模拟通路：DAC0832 的 `IOUT1 → U4.AD820P NEG_IP`，`RFB → U4.OP`，`IOUT2/POS_IP → GND`，由 U4 得到 −VREF·D/256；再经 U5 的反相单位增益网络（R1=R2=R3=R4=10 kΩ）得到：

```
VOUT = +VREF × D / 256 = +5.12 V × D / 256      (D = 0…250)
```

最终原理图还包含 8 MHz 晶振与 22 pF 负载电容、NRST 10 kΩ/100 nF 复位网络、LCD 对比度电位器 RV1、各电源去耦电容及 5 路电源（+5 V、+3.3 V、+12 V、−12 V、+5.12 V）。Proteus 工程已保存为最终原理图；外部仅需这些电源轨的数值，不依赖其他工程文件。

## 4. 软件结构

- `Core/Src/main.c`：界面/按键状态机，严格的十进制电压解析（0.00…5.00 V、0.02 V 网格）与整数频率解析（8…1000 Hz），错误清空重输，`ui_process_key()` 为正式键盘输入和验证注入共用的处理函数。
- `Core/Src/wavegen.c`：TIM2 64 kHz 采样更新，32 位 DDS 相位累加器；`inc = F·67109 − (F·136+500)/1000` 为 `round(F·2^32/64000)` 的精确整数形式；确认时一次生成 256 项 DAC 码表，ISR 只累加相位、查表、写 PB0～PB7。
- `Core/Src/lcd12864.c`：AMPIRE128X64/KS0108 驱动。CS1/CS2 低有效，E 下降沿锁存；8 页×128 列帧缓存，左右片各 64 列，5×7 字库。
- `Core/Src/keypad.c`：4×4 扫描 + 独立 RESET，15 ms 消抖并等待释放。行输出用 `GPIOA->BSRR = ROW_MASK` 直接置高（BSRR 低 16 位为置位），再用 BRR 将当前扫描行拉低；**不再使用错误的 `ROW_MASK << 8` 掩码**，详见第 6 节。
- `Core/Inc/sine_table.h`：`round(127.5+127.5·sin(2πi/256))` 的 256 项形状表。
- `Core/Src/font5x7.c`：可打印 ASCII 点阵字库。

**采样率 64 kHz；8～1000 Hz 整数频率；峰压 0.00～5.00 V、步距 20 mV；正弦为查表，其余三种也统一在确认时生成相位→DAC 码表，以便用短平台保证 250/500/1000 Hz 等大相位步进时的满幅峰值。** 零幅（0.00 V）时整表为 0，输出恒为 0 V。

## 5. 验证摘要（全部来自 Proteus 原生仿真）

| 测试集 | 用例 | 结果 |
|---|---|---|
| 频率专项（8～1000 Hz、4 种波形） | 28 | 全部完成；特异频率 **19/28 = 67.86%**；最大相对误差 **0.1321%**（仿真定时/时间戳量化），均值 0.0825% |
| DAC 实际写入（PB0～PB7 原生 GPIO 日志逐点解码） | 16（含 0.00 V 边界） | 波形采样与独立 Python 模型 **全部逐点一致**；峰码全部等于设定码；最大重构峰压误差数值上为 0 mV（浮点舍入量级）；特异频率 12/16=75% |
| UI 状态机/错误输入（键值注入，原生 LCD 截图） | 4 | 10 V 和 2000 Hz 均显示 **WRONG INPUT** 并清空；合法 `SINE 1.20 V / 677 Hz` 正常进入 OUTPUT ACTIVE；运行中 RESET 返回选择界面。**该组绕过 keypad.c，仅验证 UI 逻辑** |
| 真实矩阵键盘回归（按下原理图按钮，正式 HEX） | 8 组 / 23 张 LCD | **8/8 通过**；覆盖全部 16 个矩阵键与独立 RESET；“.”现在输入为“.”、ENT 不再变成“3”；真实按钮完成 SIN 1.00 V / 677 Hz 运行与 RESET 回退 |

- 频率专项采用验证专用 HEX：在每个 DDS 相位回绕时翻转空闲 PA12，从 Simulation Log 的时间戳测量周期；验证镜像不写 DAC、不改变定时器/相位逻辑。正式镜像无 PA12 标记。
- DAC 专项采用验证专用 HEX：跳过 LCD 启动、保留真实 PB0～PB7 写入，从而能在 Proteus 日志容量内拿到约 1190 个连续采样；波形/幅值结果由这些实际采样得到。
- 首版交互专项采用相同 `ui_process_key()` 的脚本注入 HEX（不依赖鼠标坐标），只验证 UI 状态机与输入解析；正式固件只通过矩阵键盘/独立 RESET 输入。该注入方式没有覆盖行/列扫描，因此未发现 2026-12-30 用户实测报告的行掩码错误；现已新增真实按钮回归测试（见第 6 节）。
- **模拟输出范围的说明**：上述数值验证针对 MCU 引脚与 DAC 数据总线（Proteus 原生时序）；DAC 后级为带 ±12 V 供电的 AD820P 典型 I/V + 反相电路，电压重构使用 `code×5.12/256` 的标称传递关系。实际板卡的运放失调/增益误差需要在硬件上用示波器/万用表进一步校准。报告没有把仿真数据冒充为外部仪器对模拟输出端的实测。

原始数据与可复现脚本见 `Tests/` 与 `scripts/`。

## 6. 修复记录：矩阵键盘行扫描（2026-12-30）

**现象**：用户实际点击原理图按钮时，选择 SIN 后在电压输入环节按“.”，LCD 显示“2”；再按“ENT”，LCD 显示“3”，而不是确认键的预期行为。

**根因**：`Core/Src/keypad.c` 原来的行驱动掩码是

```c
#define ROW_MASK       ((1u << 8) | (1u << 9) | (1u << 10) | (1u << 11))
#define ROW_MASK_HIGH  (ROW_MASK << 8) /* 错误 */
...
GPIOA->BSRR = ROW_MASK_HIGH;
```

STM32 的 `BSRR` 低 16 位为置位、高 16 位为复位。`ROW_MASK << 8` 等于 bit16～bit19，实际复位的是 **PA0～PA3**（LCD 数据线），并没有把 PA8～PA11 拉高。`gpio_init()` 之后各行最初为高，但每轮扫描用 BRR 拉低某一行后从未恢复，扫描结束时所有行都停在低电平。下一次扫描中，任何按键都会在第 0 行检测到，于是列号保留、行号全部变成 0：第 3 行第 1 列的“.”被解码成 `k_keymap[0][1]`＝“2”，第 3 行第 2 列的“ENT”被解码成 `k_keymap[0][2]`＝“3”。

**修复**：改为直接使用 BSRR 低半区置位：

```c
#define ROW_MASK       ((1u << 8) | (1u << 9) | (1u << 10) | (1u << 11))
...
GPIOA->BSRR = ROW_MASK;        /* 全部行置高 */
GPIOA->BRR = (row == 0u) ? (1u << 8) : (row == 1u) ? (1u << 9)
           : (row == 2u) ? (1u << 10) : (1u << 11); /* 仅当前行拉低 */
```

修复后 Keil 重新构建：**0 Error(s), 0 Warning(s)**。新正式 HEX 的 SHA-256 为 `39F3C37455DDB2723C809F55EC4B50FB8B902D8AB92128BABA7C801AEA971D38`。Proteus 工程通过 Program File 引用该 HEX，无需改原理图；若仿真界面仍打开旧工程，请停止仿真、关闭并重新打开 [Stm32_WaveGen.pdsprj](Stm32_WaveGen.pdsprj) 以重新载入新 HEX。

**为什么之前“测试通过”**：首版 4 例 UI 测试用验证 HEX 直接注入 `KEY_*` 枚举值到 `ui_process_key()`，合法输入、错误清空和 RESET 逻辑确实通过了，但完全没有执行 `keypad.c` 的矩阵扫描，所以该错误能逃过测试。这是我的测试方法缺陷，不能由那 4 例得出“键盘已验证”的结论。

**修复后的验证**：新增 `Tests/run_proteus_keypad_tests.py`，在最终工程副本中绑定真实 BUTTON 控件，在 Proteus 仿真运行时逐个按下/松开，运行未经修改的正式 HEX，并截取 LCD。共 8 组场景、23 张截图，覆盖全部 16 个矩阵键（0～9、`.`、ENT、SIN、SQR、TRI、SAW）和 SW17 RESET，全部通过；关键结果为：

- `.` → `VOLT=._`（不再显示 2）；随后的 `ENT` → `WRONG INPUT / VALUE CLEARED`（不再显示 3）；继续 `1 . 2 ENT` → 接受 1.20 V 并进入频率页。
- 真实按钮 `SIN → 1 → ENT → 6 7 7 → ENT → ENT` → `OUTPUT ACTIVE / SINE 677 HZ / PEAK 1.00 V`。
- 运行中的真实 SW17 → 停止输出并返回 `SELECT WAVEFORM`。

测试脚本依赖 `proteus-automatic-api` 0.2.0（本次验证时临时安装，不随工程分发）和 Proteus 8.16 SP3；工程本身的打开、编译和仿真不需要该库。结果与截图见 `Tests/proteus_keypad_results.json`、`Hardware/keypad_matrix/`。
