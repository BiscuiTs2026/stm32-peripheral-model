# STM32F1 外设通用模型

这是一套 STM32F1 裸机 C 外设库。应用通过统一的 `pm_*` 接口使用 GPIO、UART、I2C、SPI、ADC、PWM 等外设。仓库附带 Keysking STM32F103C8T6 的板级配置、可烧录示例和主机测试。

## 快速开始

第一次打开仓库，可以按手头的条件选一条路径。

- [没有板子，先跑主机测试](#在电脑上跑测试)
- [有 Keysking 板子，先看串口回显](#在板子上跑-uart-回显)
- [已有 STM32 工程，直接接入库](#在自己的工程中使用)

在 GitHub 页面按 **Code → Download ZIP** 下载并解压即可。装过 Git，也可以在终端执行下面两条命令。

```sh
git clone https://github.com/BiscuiTs2026/stm32-peripheral-model.git
cd stm32-peripheral-model
```

下面的构建命令都在**仓库根目录**运行，也就是能看到 `CMakeLists.txt` 和 `CMakePresets.json` 的文件夹。Windows 上可以在文件资源管理器打开这个文件夹，在地址栏输入 `powershell` 后按 Enter。

### 在电脑上跑测试

电脑上需要两样工具。[下载 CMake（3.20 或更新）](https://cmake.org/download/)，然后安装本机 C 编译器。Windows 上可以在 Visual Studio Installer 中选择**使用 C++ 的桌面开发**，它也会安装 C 编译器 MSVC。Linux 可使用 GCC。[Microsoft 安装说明](https://learn.microsoft.com/zh-cn/cpp/build/vscpp-step-0-installation)

装好后重新打开终端，运行 `cmake --version` 确认能显示版本，再逐条执行下面的命令。三条命令依次配置项目、编译测试程序、运行测试。全部通过时，最后一条会显示 `100% tests passed`。

```sh
cmake -S tests/host -B build-host
cmake --build build-host --config Debug
ctest --test-dir build-host -C Debug --output-on-failure
```

### 在板子上跑 UART 回显

第一次装工具或接线，从 [UART 回显的新手步骤](examples/01_uart_echo/README.md) 开始。这里也列出装好工具后的简明流程，需要 CMake ≥ 3.20、Ninja、`arm-none-eabi-gcc` 和 ST-Link。

```sh
cmake --preset firmware-examples
cmake --build --preset firmware-examples
```

1. 用 STM32CubeProgrammer 和 ST-Link 将 `build-arm-examples/examples/01_uart_echo/pm_easy_uart_echo.bin` 烧录到 `0x08000000`，然后复位板子。
2. 用串口终端打开 Keysking 板载 CH343 对应的 COM 端口，设为 **115200、8 数据位、无校验、1 停止位、无流控**，关闭本地回显。
3. 发送字符 `A`，收到同一个 `A` 即可确认串口收发。想在此基础上改自己的应用，从 [回显示例的 main.c](examples/01_uart_echo/main.c) 开始。

### 在自己的工程中使用

已有 CMake 固件目标 `app` 时，把本仓放到 `third_party/stm32-peripheral-model`，在定义 `app` 后加入下面两行。应用通过公共头文件使用 `pm_*` 接口，硬件引脚通过板级 ID 指定。

```cmake
add_subdirectory(third_party/stm32-peripheral-model)
target_link_libraries(app PRIVATE pm)
```

启动文件、链接脚本和完整 CMake 例子见 [接进已有工程](#接进已有工程)。使用 CubeMX 时可从 [CubeMX 集成片段](examples/02_cubemx_integrate) 开始。GPIO、UART、I2C 等接口的调用示例见 [用法](#用法)。

## 能做什么

当前版本 **v0.10.0**（新增 ADC 多通道扫描 + DMA 模型 `pm_adc_scan`，见 changelog；v0.9.0 的 RTC/BKP 与 v0.8.0 的定时器外部占用语义不变），配套 STM32F103C8T6 最小系统板（72 MHz、20 KB RAM、64 KB Flash）。

- 驱动 GPIO、UART、SPI（主机全双工）、I2C（主机，可选错误分类计数）、ADC（单通道单次 / 多通道扫描 + DMA）、
  PWM（定时器比较输出）、软件音调、循迹、正交编码器（可选按键）、继电器、电机（DRV8833）、
  舵机（角度接口）、RTC（32 位秒计数器）与 BKP（10 个 16 位备份寄存器）；
- 定时器是共享资源：模块在 init 时声明 TIM/PSC/ARR/通道，冲突返回 `PM_ERR_CONFLICT`，
  不会静默覆盖别人的时基；端口还会探测"被非模型代码启动/重配"的定时器，遇到即拒绝
  （`PM_ERR_BUSY`，v0.8.0 起；之前误为 `PM_ERR_CONFLICT`，见 `docs/00-contract.md` §20）；
  谁占着可用 `pm_timer_claim_at()` 按 `owner_id` 查；
- 异步接口统一走事件队列：ISR 只投递事件，用户回调只在 `pm_*_poll()` 的主循环上下文执行；
- 静态分配、无 `malloc`；错误码为 `pm_err_t` 负值；超时语义统一（0 = 立即返回 `PM_ERR_AGAIN`，>0 = 有界等待）；
- 调整同款 MCU 的板级引脚时，修改 `platform/stm32f103/board.json` 并重生成板级表；
- 核心逻辑可在 PC 上用内存 mock 后端跑主机单测，不需要硬件和 ARM 工具链。

## 不能做什么

**尚未充分验证的外设**（已实现、已编译、有主机单测；有的已在板端跑过，但验证深度不够，不能当作"可用"）：

| 外设 | 尚未验证的部分 |
| --- | --- |
| SPI | 未接从机；只验证了主机初始化、中断/DMA 收发路径与主机 mock |
| I2C | 已用板载 AHT20（7 位地址 0x38）验证读时序；OLED（0x3D）已确认总线应答，显示功能待验证 |
| ADC | 单通道单次：未接真实信号源，只验证了转换流程与主机 mock。扫描 + DMA（v0.10.0）只有主机 mock，本仓未提供 F1 端口实现，上板未验证 |
| PWM | 配置与占空比换算已由板端固件上板验证（「已集成案例」）；舵机负载已于 2026-11-20 晚人工验收通过（板端 §140：五档脉宽 0°→500us…180°→2500us 与 `servo_pulse_from_deg()` 逐条吻合）；机械角度精度/带载表现未仪器测量 |
| 软件音调 | 未上板；主机 mock 覆盖生命周期与参数校验，声学效果未验证 |
| 循迹 | 已随板端固件接入本仓 core，但只验到编译通过与原命令回包不变（「已集成案例」）；极性判定与 PB14/SPI2 互斥另有主机单测 |
| 编码器 | 已上板集成：M8 逐条一致（24→−12、−12→24、`btn` 跟随），EXTI 优先级 4 未动（「已集成案例」）；上电初始 `dir=idle`，有效跳变更新、停手保持最后方向（板端 §143 裁决：不回落 `idle`、不加超时判据）；与超声的并发已由用户口述验收通过（板端 §142） |
| 继电器 | 已随板端固件接入本仓 core，编译通过与原命令回包不变（「已集成案例」）；2026-11-20 吸合声人工验收通过（板端 M3：4 声与 4 次切换一一对应、`pb5` 读回一致、高电平=吸合与声一致）；**触点带载通断仍未验**（M3 空载听声）；失效安全与两实例重入另有主机 mock |
| 电机 | 寄存器级已随板端固件上板验证（「已集成案例」）；2026-11-20 上午人工验收通过（板端 M4：正反转均从静止起动、25/50/75/100 占空比八组全过、转速随占空比变化、`fwd/rev` 对应两种相反转向）；**机械制动效果（brake 是否真停转子）仍未验**；形态仅适用 DRV8833 |
| 超声 | 已上板且 `DIST` 有读数；2026-11-20 晚人工验收通过（板端 §141：`DIST cm=111.6 us=6471` 换算逐位核对，用户判定"没有问题，可通过"）；**未用尺子逐点对照，绝对误差/线性度未量化**；与编码器的并发已由用户口述验收通过（板端 §142，无原始回包留存） |
| 舵机 | 已上板并于 2026-11-20 晚人工验收通过（板端 §140：五档脉宽与 `servo_pulse_from_deg()` 逐条吻合、`PWM stat/dbg` 自洽）；机械角度/到位抖动/回弹、堵转电流、长时间保持未仪器测量 |
| RTC | 只验证了主机 mock 的生命周期与冷/热备份域分支；LSE 起振、断电保时、CNT 写入后走时未上板验证 |
| BKP | 只验证了主机 mock 的读写与越界；真实备份域写入、掉电保持与 VBAT 行为未上板验证 |

已在真实板卡上验证的只有：时钟（HSE→PLL 72 MHz）、UART 收发、I2C 对 AHT20 的读时序；
外加 PWM 通道、电机、舵机、编码器、继电器、循迹、超声——它们由真实固件集成后上板，但各自验到
哪一步差别很大，见「已集成案例」的分级表。

此外当前不提供 DMA 通用抽象、Flash、看门狗与 FreeRTOS 集成。仓库提供两套 CMake presets（CMake ≥ 3.20）。
RTC 只提供 32 位秒计数器与日历换算，不提供闹钟、唤醒与亚秒读回；
同一硬件定时器的通道共享周期，不同频率同时使用会返回 `PM_ERR_BUSY`，跨模块抢同一颗
定时器返回 `PM_ERR_CONFLICT`。

---

## 验证状态

| 项目 | 状态 | 证据 |
| --- | --- | --- |
| 时钟 | HSE→PLL 72 MHz | `pm_clock_init()` 配置；HSE 起振失败回落 HSI 8 MHz，`pm_platform_core_clock()` 可读实际主频 |
| ARM 交叉编译 | 通过 | `arm-none-eabi-gcc 14.3.1`，无项目代码警告 |
| 链接 | 通过 | Flash 28540 B / 64 KB（43.55%），RAM 3376 B / 20 KB（16.48%） |
| 产物 | 已生成 | `pm_f103_demo`（ELF）/ `.bin`（28540 B）/ `.hex` / `.map` |
| 主机单测 | 通过 | 804 项断言，0 失败（Windows，GCC 16.2，C11） |
| 动态分配 | 不存在 | `nm` 中无 `malloc` / `free` / `_sbrk` |
| 向量表 | 正确 | 首字 `0x20005000`（20 KB RAM 顶），Reset_Handler `0x08000229`（Thumb） |
| **上板运行** | **部分验证** | 时钟与 UART 收发已在真实板卡上验证；I2C 已用板载 AHT20（7 位地址 0x38）验证触发/读取时序；PWM 通道、电机、舵机、编码器、继电器、循迹、超声已由板端固件集成并上板，验证深度逐条不同（「已集成案例」）；SPI、ADC、软件音调未接真实器件/负载 |

未做上板验证的部分不写成"可用"。

**I2C 器件事实**（针对本板）：本板 I2C1 上的 OLED（0x3D，驱动芯片 CH1116）与 AHT20
温湿度传感器（7 位地址 0x38）都是**板载器件**，不是外部模块；另有一个 I2C 排针与两者共用 PB6/PB7。
因此 I2C 可以直接用板载器件验证。AHT20 已用于验证"命令触发型器件"的时序
（触发写 + STOP → 等待 → 读，见 `docs/00-contract.md` §12.3）；OLED 已确认总线应答，显示功能待验证。

### Flash/RAM 增量

| 版本 | 内容 | Flash | RAM | 相对上一版 |
| --- | --- | --- | --- | --- |
| v0.1 | GPIO + UART | 7848 B（11.98%） | 2224 B（10.86%） | — |
| v0.2 | + SPI（IT + DMA） | 13104 B（20.00%） | 2728 B（13.32%） | +5256 B / +504 B |
| v0.3 | + UART RX 与 SPI MISO 引脚修复、I2C | 18896 B（28.83%） | 2840 B（13.87%） | +5792 B / +112 B |
| v0.4 | + ADC（单次转换）与 PWM（TIM2/TIM4 比较输出） | 24424 B（37.27%） | 3104 B（15.16%） | +5528 B / +264 B |
| v0.5 | + 软件音调 / 循迹 / 编码器 / 定时器仲裁 | 28048 B（42.80%） | 3376 B（16.48%） | +3624 B / +272 B |
| v0.6 | + 定时器外部占用探测 / 编码器可选按键 / 舵机 / I2C 错误分类 | 28436 B（43.39%） | 3384 B（16.52%） | +388 B / +8 B |
| v0.7.0 | + 定时器号对齐板端 / 时基交叉相乘 / PB9 只用软件音调 / MIT 许可 | 28536 B（43.54%） | 3376 B（16.48%） | +100 B / −8 B |
| v0.7.1 | **仅文档补丁**：代码与 v0.7.0 完全相同；新增「已集成案例」+ 四处验证状态表述修正 | 28536 B（43.54%） | 3376 B（16.48%） | 0 / 0 |
| v0.8.0 | 外部占用改报 `PM_ERR_BUSY`（返回值语义变更）+ 新增 `pm_timer_claim_at()` 查占用方 | 28540 B（43.55%） | 3376 B（16.48%） | +4 B / 0 |
| v0.9.0 | + RTC 秒计数器（LSE 32768 分频）、BKP 备份寄存器、`pm_time` 日历换算 | 29156 B（44.49%） | 3376 B（16.48%） | +616 B / 0 |
| v0.10.0 | + ADC 多通道扫描 + DMA 模型 `pm_adc_scan`（仅核心与主机 mock） | 29168 B（44.51%） | 3376 B（16.48%） | +12 B / 0 |

v0.6 一行取自本次工作树的构建输出（提交后可用同一命令复现）；增量主要是 `pm_servo`
组合层、`pm_timer` 探测钩子与 `pm_i2c` 分类/计数，RAM 只增一个对象字段的尾部填充。

2026-11-20 复测（即表中 v0.7.0 一行；同口径：`gnu-tools-for-stm32 14.3.1+st.2`、`-Os -g3
-ffunction-sections -fdata-sections`、全新临时构建目录）：FLASH 28536 B（43.54%）、
RAM 3376 B（16.48%）。比 v0.6 一行多 100 B（时基改 64 位交叉相乘 +44 B，PWM 通道减到
3 路并补 tone 侧检查 +56 B），RAM 少 8 B（少一个通道状态槽）。

v0.5 一行取自本次工作树的构建输出（提交后可用同一命令复现）；增量主要是 HAL TIM 更新
中断路径、三组引脚/上下文表与 `pm_timer` 静态占用表（8 条）。

v0.1–v0.4 四行都在对应提交上重新 checkout、用全新构建目录实测，不是按差值推算。旧表中的
v0.1–v0.3 三行（6440 / 11704 / 18872 B）无法复现，已按实测值更正；时钟代码
（HSE→PLL）在四个版本中相同，不再计入 v0.3 的增量。

v0.3 的 +5792 B 主要来自 HAL I2C 状态机（`HAL_I2C_EV_IRQHandler` 2228 B、
`HAL_I2C_Init` 336 B、`HAL_I2C_ER_IRQHandler` 320 B、四个 `Master_*_IT` 共 828 B）
与模型/端口胶水（约 1 KB），其余为零星代码差异。
RAM 的 +112 B 是静态 `I2C_HandleTypeDef` 与端口状态（`s_i2c`，`nm` 显示 0x70）。
模块是否参与构建由 CMake 按"头文件 + 核心源文件是否存在"判定；模块存在就会被注册，
**即使 APP 不用 I2C/SPI，这部分代码也会被链接**（v0.4 四个模块都在）。

v0.4 的 Flash 增量来自 HAL ADC（`HAL_ADC_Init`、`HAL_ADC_Start_IT`、
`HAL_ADC_IRQHandler`、`HAL_ADCEx_Calibration_Start`）与 HAL TIM PWM
（`HAL_TIM_PWM_Init`、`HAL_TIM_PWM_ConfigChannel`、`HAL_TIM_PWM_Start/Stop`），
以及模型/端口胶水。RAM 的 +264 B 主要是 `ADC_HandleTypeDef`、`TIM_HandleTypeDef`
与端口静态状态（`s_adc`、`s_pwm_timer[2]`、`s_pwm[4]`）。同样地，APP 不用 ADC/PWM
时这部分也会被链接。

> **复核命令**（在仓库里把 `<commit>` 换成对应版本，工具链路径按本机调整）：
>
> ```powershell
> git switch --detach <commit>
> cmake -S . -B build-arm -G Ninja `
>       -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/arm-gcc-toolchain.cmake" `
>       -DTOOLCHAIN_ROOT="<cube>/gnu-tools-for-stm32/14.3.1+st.2/bin"
> cmake --build build-arm
> arm-none-eabi-size build-arm/pm_f103_demo
> ```
>
> Flash/RAM 取链接器打印的 `Memory region` 表（`.bin` 大小与 Flash 占用一致）。
> 对应提交：v0.1 `aa342e5`、v0.2 `917cc09`、v0.3 `7bde865`；v0.4 见 `main` 历史；
> v0.5 `76e4863`、`9b393e6`；v0.6 末提交 `4e0ae8d`。

---

## 已集成案例：真实固件上板

本仓不只停在"设计背书"：PWM 通道、电机、舵机、编码器、继电器、循迹、超声七条链已被真实固件接入，
并在 F103C8T6 板子上跑过；v0.8.0 的定时器占用表也已接入 TIM2/TIM4，并在板上真触发过
冲突与外部忙两类失败。证据来自板端仓 `BiscuiTs2026/stm32f103-bringup` 的提交
`faef317`（PWM / 电机）、`25e3ea0`（编码器）、`25ee15c`（relay / track）、`eba1e16`（sonar）、
`d72eba8`（brake）与 `e57402f` / `3c1b932`（TIM2/TIM4 claim 表与故障注入诊断）。

**集成方式**

- PWM 与电机：板端把 `include/pm/pm_pwm.h`、`include/pm/pm_pwm_math.h`、`include/pm/pm_motor.h`、
  `src/core/pm_pwm.c`、`src/core/pm_motor.c`、`src/common/pm_pwm_math.c` 逐字拷入，
  blob 与本仓 `69a578d` 双向一致，模型侧未为此改动；
- 板端用自有 TIM2 实现 `pm_pwm_ops_t`，PSC/ARR 计算仍走本仓 `pm_pwm_math`；
  电机链改为调用本仓 `pm_motor`；
- 编码器、继电器、循迹、超声随后按同样方式改走本仓 core，替换掉板端原来的自有实现；
  各自的时序/中断后端仍由板端提供；
- 定时器占用表：板端把 v0.8.0（`0e56b1c`）的 `include/pm/pm_timer.h`、`src/common/pm_timer.c`
  逐字引入，TIM2（电机）与 TIM4（舵机）的 init 改走 `pm_timer_claim/release/retime`；
  板端原有只读探测保留，只用于把 `PM_ERR_BUSY` 细分为 `err=timer` / `err=remap`。

**分级实测（引用时不要压成一句"已验证"）**

| 链路 | 板端提交 | 验到哪一步 |
| --- | --- | --- |
| PWM 通道 | `faef317` | 编译 0 error / 0 项目代码警告，烧录带回读校验通过；M4 十五项寄存器级验收与集成前逐条一致：`ccr1` = 1080 / 2880 / 3600、`ccr2` = 1800、占空比 101 → `err = range`、停止后 `err = idle` |
| 电机 | `faef317`、`d72eba8` | 寄存器级：方向/占空比/停止读回一致；`brake` 补了 `MOTOR brake`，两路 1000‰，`ccr1 = 3600`、`ccr2 = 3600`，随后 `set()` 立即退出无残留。2026-11-20 上午人工验收（板端 M4，`manual-m4-startmatrix.log`）：正反转均从静止起动、25/50/75/100 占空比八组全过、转速随占空比变化、`fwd/rev` 对应两种相反转向；**机械制动效果需人看转子，仍未验** |
| 编码器 | `25e3ea0` | M8 逐条一致：24→−12、−12→24、`btn` 跟随；上电初始 `dir=idle`，有效跳变更新、停手保持最后方向（板端 §143 裁决：不回落 `idle`、不加超时判据）；EXTI 优先级 4 未动。2026-11-20 晚与超声并发由用户口述验收通过（板端 §142，无原始回包留存） |
| 继电器 / 循迹 | `25ee15c` | 命令行为：编译通过、原有命令回包不变。继电器 2026-11-20 吸合声人工验收通过（板端 M3，`manual-m3-relay.log`）：4 声与 4 次切换一一对应、`pb5` 读回 0→1→0→1→0、高电平=吸合与声一致；**触点带载通断未测**（M3 空载听声）。循迹：遮挡动态本轮未复测，循迹判向与真实赛道**未验** |
| 超声 | `eba1e16` | 已上板，`DIST` 有读数（5.9–7.1 cm 连续 20+ 次无 timeout，板端 §133）；2026-11-20 晚人工验收通过（板端 §141：`DIST cm=111.6 us=6471` 换算逐位核对，用户判定"没有问题，可通过"）；**未用尺子逐点对照，绝对误差/线性度未量化**；11-19 版同位置 ~99 cm 与新版 ~6 cm 的差异未复现对照（环境是否变化未知）；与编码器并发由用户口述验收通过（板端 §142） |

**定时器占用表（v0.8.0，`e57402f` / `3c1b932`）**

| 项 | 板端回包 | 证明了什么 |
| --- | --- | --- |
| 表内容 | `MOTOR claims t2=2 o=33 r=pwm psc=0 arr=3599 ch=0x01 o=34 r=pwm psc=0 arr=3599 ch=0x02 t3=0 t4=1 o=36 r=pwm psc=21 arr=65453 ch=0x04` | TIM2 两条（owner 33/34 = 0x21/0x22，电机 CH1/CH2）与 TIM4 一条（owner 36 = 0x24，舵机 CH3）确实由真实外设 init 登记，不是 mock 造出来的表项 |
| 内部冲突 | `MOTOR conflict t2=conflict t4=ok rel=ok` | 电机仍持 TIM2 时，以另一 owner / TONE 角色二次申请同一 `hw_id` 被拒为 `PM_ERR_CONFLICT`，不静默覆盖电机时基；同 PSC/ARR 的 TIM4 CH4 兼容申请成功并正常释放 |
| 外部占用 | 先 `PWM buz 4000`，再申请 TIM3 → `MOTOR busy t3=busy rel=state` | 表外已启动的 TIM3 被端口探测为忙，返回 `PM_ERR_BUSY`；无 claim 可释放，`release` 回 `PM_ERR_STATE` |
| CEN 裸占用 | `MOTOR err=timer` + `MOTOR force mode=cen bits=1 claims=2->2` | 外部置 `CR1.CEN` 后走 `PM_ERR_BUSY` 判据；注入结束 claim 数 2→2，表还原 |
| remap 裸占用 | `MOTOR err=remap` + `MOTOR force mode=remap bits=2 claims=2->2` | 外部置 AFIO `TIM2_REMAP` 后走 `PM_ERR_STATE` 判据；`mapr` 回 0，故障前后 MOTOR 与舵机命令逐字一致 |

这行证据的意义：模型的冲突判据确实被**真实外设的调用路径**执行过。板端 `pm_pwm` 的 TIM2/TIM4
open 直接调 v0.8.0 的 `pm_timer_claim()`，回包能按 `owner_id` 反查到两条电机 claim 和一条舵机
claim；内部不兼容占用、表外已启动、CEN、remap 四条分支也都在板上各触发过一次，而不是只有
主机单测的 mock 覆盖。`MOTOR force timer|remap` 是**仅调试用**入口，生产固件不应依赖
（板端 INDEX §145）。

**尺寸（板端整机）**：板端 `e57402f`（TIM2/TIM4 接入 v0.8.0 claim 表，
`-DPM_ENABLE_SONAR=ON`）**FLASH 35032 B / RAM 6040 B**；`3c1b932`（在其上加
`MOTOR force timer|remap` 诊断入口，同一配置）**35968 B / 6048 B**（较 `e57402f`
+936 / +8）。接入 claim 表时相对板端上一版 33136 / 5504 B 为 +1896 / +536 B。
提醒：这些是**板端整机数字**，不是本仓 demo 的 `28540 B / 3376 B`（demo 见上表）；
默认 `PM_ENABLE_SONAR=OFF` 组合后续已实测为 **35132 B / 6024 B**（2026-11-20，板端 `INDEX.md` §147）；
本节此前引用的 31316 B / 5448 B 与 32084 B / 5472 B 是 claim 表接入之前的整机值，已不代表当前集成。

**边界**

- 七条链路的验证深度见上表：PWM 通道与编码器到了"逐条一致"；电机、编码器并发、继电器吸合声、
  超声距离换算、舵机五档脉宽均已人工验收（2026-11-20，验到哪一步见上表）；循迹只到编译与回包；
  超声未用尺子逐点对照、绝对误差未量化；机械制动效果未验；
- 占用表只验到"四条判据各触发一次、claim 表与寄存器恢复干净"；`MOTOR force` 是调试注入，
  不证明真实外部设备会主动让出定时器；
- `stop(BRAKE)` 在模型侧就是两路 1000‰；板端已补 `MOTOR brake`，寄存器层可证，
  机械制动效果未验；
- 软件音调仍是板端自有实现；舵机机械角度精度未仪器测量；蜂鸣器听感已人工验收通过
  （板端 M5：1k/2k/2.7 kHz 三段可闻递升、off 完全静音，无声级记录）。

**接入注意**

- **同名不同物**：本仓 `include/pm/pm_pwm.h` 是"通道对象"契约（init → set_duty → deinit），
  板端早期的同名头却是舵机/蜂鸣器的固定 API。集成时两者撞名，板端已把那份改名 `pm_servo.h`
  让位。后续使用者不要把器件便利 API 塞进 `pm_pwm.h`：一个头只承诺一种语义。
- **超声的 EXTI 优先级**必须与被占用的其它中断错开：本板 sonar 用 5、编码器 4。
  两者撞在一起会丢回波边沿且不会报错，表现成"偶尔读不到"，很难查。

---

## 目录与职责

```
docs/00-contract.md     接口契约（规范，先读这个）
docs/01-layering.md     目录、依赖、时序、移植
docs/02-changelog.md    结构性变更记录与文件移动留痕
docs/03-boardgen.md     板级生成与校验
include/pm/             公共头，无厂商类型
include/pm/pm_easy.h    静态 UART 声明与事件泵
src/core/               与硬件无关的模型（可在主机编译）
src/common/             与硬件无关的纯逻辑（时基数学、定时器仲裁、日历换算），任何层可依赖
src/osal/               Cortex-M3 的时基与临界区
src/port/stm32f1/       HAL 后端、UART/SPI/I2C/ADC/PWM/tone/track/encoder ISR、pm_port_get()
platform/stm32f103/     board.json、生成的板级表、启动文件、链接脚本、HAL 配置
examples/               UART 回显固件与 CubeMX 集成片段
CMakePresets.json       固件和示例构建 presets
tests/host/             内存 mock 后端 + 主机单测
third_party/            CMSIS 与 ST HAL 子集（BSD-3-Clause，原样分发）
```

---

## 接进已有工程

> **使用前必读**：`include/pm/*.h` 里的 `struct pm_xxx` 字段（`magic`、`state` 等）是公开可见的——
> 对象由调用方静态分配。但**结构体布局不承诺 ABI 稳定**：跨版本不要按字段偏移序列化，
> 也不要直接改字段。`PM_ERR_BUSY` / `PM_ERR_STATE` 等生命周期校验依赖 `magic`/`state`，
> 手改字段会让校验失效、行为不可预期。只使用 `pm_*()` 接口。

`pm` 是聚合 target，已带齐所有用法要求：

- include：`include/pm`（公开头之间用 `#include "pm_common.h"` 这类同目录写法）、`include`、
  板级表目录，以及 HAL/CMSIS 头路径——**不需要你再手写 `-I`**；
- 宏：`USE_HAL_DRIVER`、`STM32F103xB`；
- 编译与**链接**两端的 `-mcpu=cortex-m3 -mthumb`（只加在编译端会在链接时报
  `Unknown destination type (ARM/Thumb)`）；
- `third_party/` 里的 HAL 目标文件（经 `pm_hal` 传递，不必自己逐个列源文件）。

APP 侧提供启动文件、链接脚本与 `main()`。下例在已配置 ARM 工具链且启用了 C 和 ASM 的工程中使用，启动文件和链接脚本来自本仓。

```cmake
add_subdirectory(third_party/stm32-peripheral-model)

add_executable(app
    src/main.c
    third_party/stm32-peripheral-model/platform/stm32f103/startup_stm32f103xb.s
    third_party/stm32-peripheral-model/third_party/cmsis/device/source/system_stm32f1xx.c
)
target_link_libraries(app PRIVATE pm)
target_link_options(app PRIVATE
    -T${CMAKE_CURRENT_SOURCE_DIR}/third_party/stm32-peripheral-model/platform/stm32f103/stm32f103c8.ld
    --specs=nano.specs
    --specs=nosys.specs
    -Wl,--gc-sections
)
```

作为子工程时 `PM_BUILD_DEMO` 默认 OFF，不会往你的工程里加可执行文件。
APP 侧只 include 公共头与板级表：

```c
#include "pm_pwm.h"
#include "board_f103c8.h"
```

两条接缝默认都有实现，不用你抄：`pm_port_get()` 在 `src/port/stm32f1/`，
OSAL 在 `src/osal/pm_osal_port_cm3.c`（Cortex-M3）。只有在自写后端时才需要照
`include/pm/pm_port.h` 与 `docs/00-contract.md` §9 的 `pm_osal_*` 契约实现一份。

- 同款 MCU 换板时，在 `platform/stm32f103/board.json` 更新引脚并运行板级生成器。见 [移植说明](docs/01-layering.md)。
- 换芯片新写 `src/port/<chip>/` 与一份 OSAL，`src/core` 与 `include/pm` 不动（§10）；
- 只做主机测试时不需要 HAL：照 `tests/host/CMakeLists.txt`，用 `pm_port_mock.c` +
  `pm_osal_host.c` 顶替后端。

---

## 构建

工具链：`arm-none-eabi-gcc` 14.x、CMake ≥ 3.20、Ninja。工具链在 PATH 中时可直接运行。

```sh
cmake --preset firmware
cmake --build --preset firmware
```

使用 `firmware-examples` preset 可同时构建 [UART 回显](examples/01_uart_echo) 和
[CubeMX 集成片段](examples/02_cubemx_integrate)。手动配置时可用 `-DPM_BUILD_EXAMPLES=ON`
启用示例，其默认值为 OFF。用 `pm_easy.h` 声明静态 UART 对象和缓冲，再由主循环的
`pm_system_poll()` 派发事件。UART RX 数据由回调显式读取。

`cmake/arm-gcc-toolchain.cmake` 按以下优先级解析工具链：

1. `-DTOOLCHAIN_ROOT=<gcc bin 目录>`（cmake 命令行）；
2. 环境变量 `TOOLCHAIN_ROOT`；
3. 默认不设前缀，由 CMake 从 `PATH` 查找 `arm-none-eabi-*`。

所以工具链已在 `PATH` 中时无需额外参数；使用 STM32Cube、xPack 等 bundle 时显式指过去即可：

```powershell
cmake -S . -B build-arm -G Ninja `
      -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/arm-gcc-toolchain.cmake" `
      -DTOOLCHAIN_ROOT="<cube>/gnu-tools-for-stm32/<version>/bin"
cmake --build build-arm
```

工具链文件必须给绝对路径：CMake 4 会把相对路径按构建目录解析，写成
`-DCMAKE_TOOLCHAIN_FILE=cmake/...` 会在全新构建目录里找不到文件。

产物在 `build-arm/`：`pm_f103_demo`（ELF，无扩展名）、`.bin`、`.hex`、`.map`，构建结束会打印 Flash/RAM 占用。

## 主机单测

在 `tests/host` 目录可运行 `cmake --preset host`、`cmake --build --preset host` 和
`ctest --preset host`。主机单测使用本机 C 编译器，也可以从仓库根目录手动运行。

```powershell
cmake -S tests/host -B build-host
cmake --build build-host --config Debug
ctest --test-dir build-host -C Debug --output-on-failure
```

`ctest` 与直接跑 `build-host/Debug/pm_host_tests.exe` 等价，二者之一即可；
输出形如 `804 checks, 0 failure(s)`，退出码 0 表示全过。

最小单测示例（加到 `tests/host/test_main.c`，并在 `main()` 里调用）：

```c
static void test_ringbuf_minimal(void)
{
    uint8_t storage[8];
    pm_ringbuf_t rb;

    CHECK(pm_rb_init(&rb, storage, 8) == PM_OK);
    CHECK(pm_rb_free(&rb) == 7);    /* 8 字节缓冲留一格区分空/满 */
    CHECK(pm_rb_used(&rb) == 0);
}
```

`CHECK` 宏自己计数，失败时打印文件名与行号；断言总数变化时同步更新 README 里的断言数（当前 804）。

---

## 用法

### GPIO

```c
#include "pm_gpio.h"
#include "board_f103c8.h"

pm_gpio_pin_t led = { .id = BOARD_GPIO_LED_BLUE };
pm_gpio_cfg_t cfg = {
    .dir = PM_GPIO_DIR_OUT,
    .pull = PM_GPIO_PULL_NONE,
    .speed = PM_GPIO_SPEED_LOW,
    .initial_level = PM_GPIO_LEVEL_LOW,
};

(void)pm_gpio_configure(led, &cfg);
(void)pm_gpio_toggle(led);
```

### UART（异步、非阻塞）

```c
static pm_uart_t s_uart;
static uint8_t   s_rx[256];
static uint8_t   s_tx[512];

static const pm_uart_cfg_t cfg = {
    .hw_id = BOARD_UART_DEBUG,      /* USART2, PA2/PA3 */
    .baudrate = 115200,
    .parity = PM_UART_PARITY_NONE,
    .stop_bits = PM_UART_STOP_1,
    .data_bits = 8,
    .rx_storage = s_rx, .rx_size = sizeof(s_rx),
    .tx_storage = s_tx, .tx_size = sizeof(s_tx),
};

(void)pm_uart_init(&s_uart, &cfg);

/* 主循环里 */
size_t got;
if (pm_uart_read(&s_uart, buf, sizeof(buf), &got) == PM_OK) {
    (void)pm_uart_write(&s_uart, buf, got, NULL, PM_UART_TIMEOUT_NOW);
}
pm_evt_t evt;
while (pm_uart_poll(&s_uart, &evt, NULL, NULL)) {
    /* 处理 RX_DATA / TX_DONE / ERROR */
}
```

关键行为：

- `pm_uart_write` 只入队，不忙等发送完成；
- 接收字节全部由 ISR 搬进环形缓冲，主循环读取；
- 用户回调只在 `pm_uart_poll` 里执行，永远不在中断上下文；
- 缓冲区满时丢数据并计数，可通过 `pm_uart_get_stats` 观测。

### SPI（主机、全双工）

```c
static pm_spi_t s_spi;
static uint8_t  s_tx[4];
static uint8_t  s_rx[4];

static const pm_spi_cfg_t spi_cfg = {
    .hw_id     = BOARD_SPI_2,       /* PB13/PB14/PB15，与 KEY2/循迹/编码器按键复用 */
    .clock_hz  = 1000000,
    .mode      = PM_SPI_MODE_0,
    .bit_order = PM_SPI_MSB_FIRST,
    .nss       = PM_SPI_NSS_SOFT,   /* 片选由 GPIO 控制 */
    .use_dma   = false,
};

(void)pm_spi_init(&s_spi, &spi_cfg);

size_t done;
pm_err_t rc = pm_spi_transfer(&s_spi, s_tx, s_rx, 4, &done, 10);
if (rc == PM_OK) {
    /* done == 4，s_rx 已收到 4 字节 */
}
```

- `timeout > 0` 时等待完成，到期自动中止并返回 `PM_ERR_TIMEOUT`，`done` 是已时钟出的字节数；
- `timeout == 0` 启动后立即返回，未完成返回 `PM_ERR_AGAIN`；此后 `tx/rx` 归驱动借用，
  直到 `pm_spi_poll` 取到 `PM_EVT_SPI_DONE` 或 `PM_EVT_SPI_ERROR` 才能复用；
- `use_dma = true` 走 DMA1 通道；DMA 初始化失败直接返回错误，不静默降级；
- 完成/错误中断只清标志、计数、投递事件，用户回调只经 `pm_spi_poll` 在主循环执行。

完整规则见 [docs/00-contract.md](docs/00-contract.md) 第 11 节。

### I2C（主机、中断状态机）

```c
static pm_i2c_t s_i2c;
static const uint8_t s_trigger[] = {0xAC, 0x33, 0x00};
static uint8_t s_buf[6];

static const pm_i2c_cfg_t i2c_cfg = {
    .hw_id    = BOARD_I2C_1,       /* PB6 SCL / PB7 SDA */
    .clock_hz = 100000,
};

/* 传感器上电且校准就绪后，触发一次测量。 */
size_t done;
pm_err_t rc = pm_i2c_init(&s_i2c, &i2c_cfg);
if (rc == PM_OK) {
    rc = pm_i2c_write(&s_i2c, 0x38, s_trigger, sizeof(s_trigger), &done, 100u);
}
if (rc == PM_OK) {
    pm_osal_delay_ms(80u);
    rc = pm_i2c_read(&s_i2c, 0x38, s_buf, sizeof(s_buf), &done, 100u);
}
if (rc == PM_OK && (s_buf[0] & 0x80u) == 0u) {
    /* done == 6，测量已完成。 */
}

pm_evt_t evt;
while (pm_i2c_poll(&s_i2c, &evt, NULL, NULL)) {
    /* I2C_DONE / I2C_ERROR */
}
```

- 提供 `pm_i2c_write` / `pm_i2c_read` / `pm_i2c_write_read` 三种事务；
- 不用 HAL 的阻塞版本：字节推进全部由 I2C 事件中断完成，模型只做有界等待；
- `timeout == 0` 时立即返回 `PM_ERR_AGAIN`，缓冲区在 `I2C_DONE/I2C_ERROR` 被 poll 到之前归驱动借用；
- 超时通过 `HAL_I2C_DeInit + Init` 复位外设，`done` 报告已移动字节数；**不做总线清除**；
- 实际 SCL 由 `pm_i2c_clock_hz()` 从 CCR 与 PCLK1 反算，不是回显请求值；
- 默认所有硬件错误都返回 `PM_ERR_IO`；`pm_i2c_set_error_counting(&s_i2c, true)` 后，
  AF 返回 `PM_ERR_NACK`，BERR/ARLO/OVR 返回 `PM_ERR_BUS`，计数用 `pm_i2c_get_error_counts` 取；
  开启时计数先清零，`stats.last_error` 与事件 `arg` 仍是原始掩码（契约 §12.7）；
- `pm_i2c_write_read` 的 repeated START 只适用于**寄存器型**器件（写寄存器地址后直接读）；
- **命令触发型**器件（AHT20 等：写一条命令即开始内部转换）必须
  `pm_i2c_write`（STOP 结束）→ `pm_osal_delay_ms()` → `pm_i2c_read`。
  用 `write_read` 会读到上一次结果，并可能带假忙位（板端实测见 `docs/00-contract.md` §12.3）。

完整规则见 [docs/00-contract.md](docs/00-contract.md) 第 12 节。

### ADC（单通道、单次转换）

```c
static pm_adc_t s_adc;

static const pm_adc_cfg_t adc_cfg = {
    .hw_id       = 0u,                    /* ADC1 */
    .channel     = BOARD_ADC_POT,         /* PA5 */
    .sample_time = PM_ADC_SAMPLE_55CYCLES_5,
    .vref_mv     = 3300u,
};

(void)pm_adc_init(&s_adc, &adc_cfg);

uint16_t raw;
uint16_t mv;
if (pm_adc_read(&s_adc, &raw, 10u) == PM_OK) {
    mv = pm_adc_to_mv(&s_adc, raw);       /* raw * 3300 / 4095 */
}

pm_evt_t evt;
while (pm_adc_poll(&s_adc, &evt, NULL, NULL)) {
    /* ADC_DONE（arg = 原始值）/ ADC_ERROR（arg = HAL 错误掩码） */
}
```

- 单通道、单次、软件触发；没有扫描序列和连续模式；
- `timeout > 0` 有界等待，到期停止转换并返回 `PM_ERR_TIMEOUT`；
- `timeout == 0` 启动后返回 `PM_ERR_AGAIN`，结果从 `ADC_DONE` 事件取；
- NTC 分压源阻抗较高，建议 `PM_ADC_SAMPLE_55CYCLES_5` 或更长；
- PA5 与 SPI1_SCK 复用，用 SPI1 前必须先 `pm_adc_deinit`。

完整规则见 [docs/00-contract.md](docs/00-contract.md) 第 13 节。

### ADC 扫描 + DMA（v0.10.0）

```c
static pm_adc_scan_t s_scan;

static const pm_adc_scan_cfg_t scan_cfg = {
    .hw_id       = 0u,                       /* ADC1 */
    .count       = 2u,
    .channels    = { 4u, 5u },               /* PA4=NTC, PA5=pot，按 rank 顺序 */
    .sample_time = PM_ADC_SAMPLE_55CYCLES_5,
    .vref_mv     = 3300u,
};

(void)pm_adc_scan_init(&s_scan, &scan_cfg);
(void)pm_adc_scan_start(&s_scan);            /* DMA 完成后端口回调 hw_done */

uint16_t raw[2];
if (pm_adc_scan_read(&s_scan, raw, 2u) == PM_OK) {
    uint16_t mv = pm_adc_scan_to_mv(&s_scan, raw[0]);
}
```

- 一次扫描按 `channels[]` 顺序转换 `count`（1～4）个通道，端口用连续扫描 + DMA 搬运，
  完成后在 DMA 中断里调 `pm_adc_scan_hw_done()`；模型不阻塞。
- `pm_adc_scan_read()` 在首轮完成前返回 `PM_ERR_AGAIN`，上一轮出错返回 `PM_ERR_IO`，
  `cap < count` 返回 `PM_ERR_PARAM`。
- 与单次模型 `pm_adc` 并存，二者共用同一 ADC 实例时由接入方保证不并发。
- 本仓只提供核心与主机 mock；F1 板上实现（ADC1 + DMA1_Channel1）在板端固件里，未回灌本仓。

完整规则见 [docs/00-contract.md](docs/00-contract.md) §13.8。

### PWM（定时器比较输出）

```c
static pm_pwm_t s_servo;

static const pm_pwm_cfg_t servo_cfg = {
    .hw_id         = BOARD_PWM_SERVO,     /* PB8, TIM4_CH3 */
    .freq_hz       = 50u,
    .duty_permille = 75u,                 /* 1.5 ms */
};

(void)pm_pwm_init(&s_servo, &servo_cfg);  /* 配置后立即输出 */

/* 舵机常用脉宽接口 */
(void)pm_pwm_set_pulse_us(&s_servo, 1500u);

/* 需要时停/开输出，不改配置 */
(void)pm_pwm_enable(&s_servo, false);
(void)pm_pwm_enable(&s_servo, true);
```

- 占空比用千分比（0～1000），不引入浮点；对外协议是百分数（0～100），由模型侧适配层按
  `pct × 10` / `permille ÷ 10` 换算（契约 §14.1，决策 0018）；
- 时基由端口决定（本板电机 PSC 0 / ARR 3599；舵机早期手写 71/19999，集成后改走 `pm_pwm_timing_compute` 选定 PSC 21 / ARR 65453，板端 §143 裁决保留，均已实测）；
  端口写寄存器前必须用 `pm_pwm_timing_matches()` 在 10‰ 容差内复核，`timing_compute()` 只是可选工具；
- `pm_pwm_set_pulse_us` 按当前频率换算，超过一个周期截断到 1000‰；
- **同一定时器的通道共享周期**：PA0/PA1 同属 TIM2，PB8 是 TIM4 在本板唯一开出的通道。
  兄弟通道已打开且频率不同时，第二个 `init` 返回 `PM_ERR_BUSY`，不会静默改期；
  蜂鸣器走 TIM3 软件音调（见下文"音调 / 循迹 / 编码器"），不占 TIM4，与舵机可同时运行。

完整规则见 [docs/00-contract.md](docs/00-contract.md) 第 14 节。

### 舵机（角度接口，v0.6）

```c
static pm_servo_t s_sg90;

static const pm_servo_cfg_t servo_cfg = {
    .hw_id = BOARD_PWM_SERVO,             /* 仍是一个 PWM 通道 */
    .freq_hz = 50u,
    .range = {
        .angle_min_deg  = PM_SERVO_SG90_ANGLE_MIN,   /* 0   */
        .angle_max_deg  = PM_SERVO_SG90_ANGLE_MAX,   /* 180 */
        .pulse_min_us   = PM_SERVO_SG90_PULSE_MIN_US,/* 500 */
        .pulse_max_us   = PM_SERVO_SG90_PULSE_MAX_US,/* 2500 */
    },
    .start_angle_deg = 90u,               /* 必填：init 立即驱动到这个位置 */
};

(void)pm_servo_init(&s_sg90, &servo_cfg);
(void)pm_servo_set_angle(&s_sg90, 45u);   /* 越界返回 PM_ERR_RANGE，不夹紧 */

uint16_t us;
(void)pm_servo_pulse_from_angle(&servo_cfg.range, 45u, &us);  /* 纯函数，可单测 */
```

- 换 SG90 以外的舵机只改 `range` 四个端点，逻辑不动；
- `freq_hz` 必须容得下 `pulse_max_us`（1 ms 帧装不下 2.5 ms 脉宽时 init 返回 `PM_ERR_RANGE`）；
- 越界不夹紧、不静默改角度，上一次位置保持不变；
- 与 `pm_pwm` 共用定时器仲裁：同一定时器的通道必须同频率。

完整规则见 [docs/00-contract.md](docs/00-contract.md) 第 24 节。

### 软件音调 / 循迹 / 编码器

```c
static pm_tone_t    s_tone;
static pm_track_t   s_track;
static pm_encoder_t s_enc;

/* 蜂鸣器：TIM3 更新中断翻转 PB9，接口只有频率与占空比 */
static const pm_tone_cfg_t tone_cfg = {
    .hw_id = BOARD_TONE_BUZZER, .freq_hz = 2000u, .duty_permille = 500u,
};
(void)pm_tone_init(&s_tone, &tone_cfg);
(void)pm_tone_set(&s_tone, 1000u, 500u);
(void)pm_tone_off(&s_tone);          /* 静音；不是占空比 0 */

/* 循迹：PB14 数字量，active_level 是配置而不是猜测 */
static const pm_track_cfg_t track_cfg = {
    .hw_id = BOARD_TRACK_LEFT, .active_level = PM_GPIO_LEVEL_LOW,
};
(void)pm_track_init(&s_track, &track_cfg);
bool on_line = false;
(void)pm_track_read_raw(&s_track, &on_line);

/* 编码器：PA8/PA9 双沿，计数在 core 里解码；按键是可选能力 */
static const pm_encoder_cfg_t enc_cfg = {
    .hw_id = BOARD_ENCODER_LEFT, .invert = 0u,
    .has_button = 1u,                /* 0（或不写）= 没接按键，查询返回 PM_ERR_DISABLED */
};
(void)pm_encoder_init(&s_enc, &enc_cfg);
int32_t ticks = pm_encoder_count(&s_enc);

bool pressed = false;
if (pm_encoder_button(&s_enc, &pressed) == PM_OK && pressed) {
    /* 按键按下；极性由端口定义（本板 KY-040 低 = 按下） */
}
```

- 音调的 tick 长度、占空比量化是端口实现细节，**不要在应用里依赖**；
- 音调与 PWM 后端按引脚互斥：若板级表另行给 PB9 加回 PWM 通道，两个后端同时 open 时
  后开的返回 `PM_ERR_CONFLICT`（两侧都检查，不依赖调用顺序）；本板默认只有软件音调，
  PB9 没有 PWM 通道；
- 循迹与 SPI2 在 PB14 上互斥，后开的返回 `PM_ERR_CONFLICT`；
- 编码器 `count` 由 ISR 写、主循环读；`pm_encoder_reset()` 不是中断安全的；
- 按键未配置时 `pm_encoder_init` 仍成功，`pm_encoder_button` 返回 `PM_ERR_DISABLED` 且
  `*pressed = false`——"没装"不是故障；本板按键在 PB15，与 SPI2_MOSI 复用，不能同时用；
- 三者都走定时器/引脚仲裁，规则见契约 §17–§20。

### RTC / BKP（v0.9.0）

```c
static pm_rtc_t s_rtc;
static pm_bkp_t s_bkp;

/* 2026-01-01 00:00:00, seconds since 2000-01-01. Used only on a cold
 * backup domain; a running RTC keeps its own counter. */
static const pm_rtc_cfg_t rtc_cfg = {
    .hw_id = 0u, .fallback_epoch = 821260800u,
};
static const pm_bkp_cfg_t bkp_cfg = { .hw_id = 0u, .count = 10u };

(void)pm_bkp_init(&s_bkp, &bkp_cfg);
(void)pm_rtc_init(&s_rtc, &rtc_cfg);

uint32_t epoch;
if (pm_rtc_now(&s_rtc, &epoch) == PM_OK) {
    pm_datetime_t dt;
    pm_time_from_epoch(epoch, &dt);      /* pure, host-testable */
}

uint16_t saved;
(void)pm_bkp_read(&s_bkp, 0u, &saved);
(void)pm_bkp_write(&s_bkp, 0u, 0x1234u);
```

- RTC 的时钟源是 LSE 32.768 kHz；`open()` 会等 `LSERDY`，失败返回 `PM_ERR_IO`，
  不会把核心时钟拖回 HSI；
- 冷备份域（`was_running == false`）由 core 写入 `fallback_epoch`，热启动保留原计数；
- `pm_rtc_now()` 返回秒；日历换算用 `pm_time_from_epoch()`，不引入浮点；
- BKP 的 10 个 16 位寄存器掉电保持；写入前 `open()` 已打开备份域写保护；
- 两者都未上板验证（只有主机 mock），见「不能做什么」表。

---

## 与四层架构的关系

这套代码对应四层架构里 **BSP 及其接口** 的部分：

```
APP → components → OSAL → BSP(本仓库的 pm_* 契约) → 芯片后端 → HAL
```

- `pm_osal.h` 是 OSAL 的对外面，裸机实现放在 `src/osal/`；
- `pm_port.h` 是 BSP 的接缝，芯片实现放在 `src/port/`；
- `common`（`include/pm/pm_common.h`、`pm_err.h`、`pm_pwm_math.h`、`pm_timer.h`、`pm_time.h`，
  实现 `src/common/`）是任何层可依赖的纯逻辑：错误码、定点数学、定时器仲裁、日历换算；
  common 不依赖任何层，也不得出现寄存器访问、HAL 调用或厂商头；
- APP 与 components 只 include `include/pm/`。

---

## 四层架构检查与 CI

`tools/check_layering.py` 不是本仓写的，是
[firmware-four-layer-architecture](https://github.com/BiscuiTs2026/firmware-four-layer-architecture)
检查器的**单文件拷贝**（上游提交 `3c507b7`，checker 3.3.1；**未跟到 3.4.1**，原因记在 `tools/CHECKER.lock` 末注）。来源与同步信息记在
`tools/CHECKER.lock`（版本、来源仓、来源提交、上游 blob、同步日期、本地补丁）；本仓除
文件头 `source-commit` 与 `SOURCE_COMMIT` 常量外不改脚本，**不修改判定规则**。

本地复现 CI 的漂移检查和分层检查。板级维护流程见 [板级资源生成](docs/03-boardgen.md)。

```bash
python3 tools/boardgen.py --check
python3 tools/check_layering.py --version --lock tools/CHECKER.lock
python3 tools/check_layering.py . --roles .arch-roles
```

第二条比对分层检查器的文件头与锁文件，任一不一致时退出 `1`。分层扫描的退出码如下。
- 退出码 `0` = ERROR 数为 0；`1` = 存在 ERROR（或工程完全没有分层信息）；`2` = 用法/路径错误。
- **ERROR** 是要修的问题：越层调用、未获准的反向依赖、跨模块全局变量、ISR 内阻塞调用、
  链接脚本固定段冲突等。
- **WARN** 是"需要人看，但按当前设计有意接受"的形态，只打印，不影响退出码与合并。

当前基线：**0 ERROR / 20 WARN**。这 20 条 WARN 是同一类设计形态，不是待修问题：

- 10 条：`src/port/stm32f1/pm_port_stm32f1.c` 第 29/33/36/39/42/45/48/51/54/57 行 include 组件层
  头文件（`pm_uart.h` 等十个模块，v0.9.0 新增 `pm_rtc.h`/`pm_bkp.h`），只取句柄类型与 ISR 钩子声明，不调用组件公开 API；
- 10 条：同文件第 397/407/419/786/798/1167/1171/1391/1400/2467 行调用 `pm_*_hw_*`
  ISR 钩子，这些钩子按契约只允许端口层在中断上下文调用。

即：WARN 记录的是"依赖倒置 + 中断回投"这两条设计选择。WARN 数量或内容变化时，
先确认没有新增真实的越层调用，再同步更新本节。

**v0.5 修过一次真实的越层**：PWM 时基数学（`pm_pwm_timing_*`）与定时器仲裁（`pm_timer_*`）
原先放在 `src/core/`（components），而端口必须直调它们，检查器报了 6 条 ERROR。
修法是把契约头（`pm_pwm_math.h`、`pm_timer.h`）与实现（`src/common/`）判为 `common`，
不是加转发函数。这 6 条当时只在工作树里、尚未提交；一旦提交，layering 作业会因退出码 1
而失败——说明门禁有效，`ci.yml` 无需改动。

`.arch-roles` 用两条 `ignore` 跳过非本仓代码：`ignore = third_party/`（CMSIS 与 ST HAL
子集，厂商代码不参与分层，上游也推荐忽略而非映射成 `bsp`）与 `ignore = build-*/`
（CMake 构建目录）。忽略范围只有这两类，不含任何本仓源码或测试。
实测扫描耗时从 42.7 s 降到 0.24 s（三次 235 / 236 / 248 ms），ERROR/WARN 计数与逐条内容不变。

### 升级检查器

1. 在上游仓库取新提交（**用 `git worktree add --detach <commit>` 或
   `git show <commit>:skill/scripts/check_layering.py`，不要拷别人正在编辑的工作副本**）；
2. 整文件覆盖 `tools/check_layering.py`；
3. 改文件头 `source-commit` **和 `SOURCE_COMMIT` 常量**——`--version` 打印的是常量，
   只改注释会被锁文件校验抓到；
4. 更新 `tools/CHECKER.lock`：`checker-version`、`source-commit`、`source-blob`
   （`git -C <上游仓> rev-parse <commit>:skill/scripts/check_layering.py`）、`synced-at`；
   `local-patches` 保持 `none`，确要本地改就在此写清原因与上游 issue；
5. 本地跑上面两条命令：版本一致、ERROR 必须为 0；WARN 有变化就核对是否仍只覆盖上面两类形态；
6. 提交信息写明旧版本 → 新版本与上游提交哈希。

### CI

`.github/workflows/ci.yml` 三个作业并列，任一失败都视为不可合并：

| 作业 | Runner | 内容 |
| --- | --- | --- |
| 主机单测 | windows-latest | 构建 `tests/host`，用 `ctest` 运行；失败即非零退出 |
| 固件构建 | ubuntu-latest | 固定下载 **GCC 14.3.rel1**（`arm-gnu-toolchain-14.3.rel1-x86_64-arm-none-eabi`，经 `TOOLCHAIN_ROOT` 传入）+ CMake/Ninja 构建 `pm_f103_demo` |
| 四层架构检查 | ubuntu-latest | 先 `--version --lock` 校验无漂移，再扫描；任一步非零即失败 |

CI 的固件工具链钉在 14.3.rel1，与本地 `gnu-tools-for-stm32 14.3.1+st.2`（ST 打包）同主版本；
若该下载地址日后失效，需同步改 `ci.yml` 与本节，不要让版本静默漂移。

**CI 实测**：`.github/workflows/ci.yml` 的三个作业已在 2026-11-20 的 `main` 上执行并通过
（run 44740232484：固件构建、主机单测、四层架构检查均 success）；固件作业的 14.3.rel1
下载地址有效。

**项目约定：编译告警即错误，不许为"编过"关掉。** 主机单测用 `/W4`（MSVC）或
`-Wall -Wextra -Wshadow -Werror`（GCC），固件构建同样把隐式声明当错误。v0.5 就有一个
真实例子：`pm_port_stm32f1.c` 用了 `memset` 但漏 `#include <string.h>`，被
`implicit-function-declaration` 挡下才没有进版本。这类漏 include 在"能编过"的宽松配置下
只表现为未定义行为，**告警开关是唯一防线**，任何 PR 都不得关闭或降级这类选项。

---

## 已知限制

- DMA 抽象、Flash、看门狗尚未实现；RTC 只提供 32 位秒计数器与日历换算，
  不提供闹钟、唤醒、亚秒读回，也未上板验证 LSE 起振与掉电走时；
- ADC 只做单通道、单次、软件触发；没有扫描、连续转换、注入通道与 DMA；未上板验证；
- PWM 只做比较输出（PWM 模式 1）；同一 TIM 的通道共享周期，TIM2 两路电机必须同频；
  本板 TIM4 只开舵机一路（蜂鸣器走 TIM3 软件音调，不占 TIM4）；通道配置已上板；
  舵机负载已人工验收通过（板端 §140），机械角度未仪器测量（「已集成案例」）；
- 软件音调只做单音方波，不做包络/音量/多音混合；每 10 µs 一次更新中断，满频 5 kHz 时
  中断率约 100 kHz；本板 PB9 没有 PWM 通道，仅板级表另行加回时才与音调按引脚互斥；
  未上板，声学未验证；
- 循迹只做单路数字量，不做多路阵列、阈值自适应与去抖；与 SPI2 在 PB14 上互斥；
  已随板端固件集成，但只验到编译与命令回包（「已集成案例」）；
- 编码器只做 AB x4 计数，不做测速、Z 相与方向滤波；`reset` 非中断安全；按键是可选能力，
  本板 PB15 与 SPI2_MOSI 复用；已上板（M8 逐条一致，「已集成案例」）；与超声并发已由用户口述验收通过（板端 §142）；
- 舵机只做角度→脉宽映射（整数、四舍五入到 µs），不做加减速、多舵机同步与反馈闭环；
  依赖的仍是 `pm_pwm` 通道，同一定时器同频率的约束不变；已上板并于 2026-11-20 晚人工验收通过
  （板端 §140），机械角度/到位抖动/回弹未仪器测量；
- 定时器仲裁表固定 8 条、按 `hw_id` 逻辑编号；只判"能不能共存"，不做自动重分配；
  参数兼容判据只有"同 PSC/ARR + 通道不重叠"一种；端口探测能发现 CEN 已置位或重映射位
  非零的裸占用（`PM_ERR_BUSY`），但"外部代码把引脚改了而没开定时器"这类占用看不见；
  不 claim 就裸用寄存器是允许的，但等于放弃冲突保护（契约 §20.2）；
- SPI 只做主机、8 位帧、单传输（无队列）；MISO 在主机模式下配为输入上拉
  （RM0008 允许输入浮空或上拉），SCK/MOSI 为复用推挽；未接从机，未上板验证；
- 本板 SPI 硬件 NSS 引脚（PA4 / PB12）已被 NTC、KEY1 占用，`PM_SPI_NSS_HARD` 会返回 `PM_ERR_PARAM`，只能用 GPIO 软件片选；
- I2C 只做主机、7 位地址、无 DMA；超时只复位外设，不做 SCL 脉冲总线恢复；
  错误分类（AF/BERR/超时等）是可选功能、默认关闭，关闭时一律 `PM_ERR_IO`；
  AHT20（7 位地址 0x38）已验证命令触发型时序，板载 OLED（0x3D）已确认总线应答，显示功能待验证；
- UART 目前是逐字节中断，尚未提供 DMA + 空闲中断的接收路径；
- port 注册表无条件引用已实现外设的 ops：不用 SPI/I2C 也会链接对应驱动，后续可按需裁剪；
- 根目录提供 `firmware` / `firmware-examples` presets，主机测试在 `tests/host` 提供 `host` preset。
- 对象结构体布局不承诺 ABI 稳定。

## 第三方代码

`third_party/` 是编译所需的最小集合，文件内容未修改，每个源文件都保留 ST/ARM 原始的版权与许可头：

| 组件 | 来源与版本 | 许可 |
| --- | --- | --- |
| STM32F1 HAL Driver | 1.1.10，随 STM32CubeF1 1.8.0（含 patch）分发 | BSD-3-Clause |
| CMSIS Core（ARM） | 随 STM32CubeF1 1.8.0 分发 | Apache-2.0 |
| CMSIS Device STM32F1xx | 随 STM32CubeF1 1.8.0 分发 | Apache-2.0 |

版权归 STMicroelectronics / ARM Limited 各自所有者。完整许可矩阵见
[third_party/ST_LICENSE.md](third_party/ST_LICENSE.md)，来源与替换说明见
[third_party/README.md](third_party/README.md)。本仓库自带链接脚本与启动配置，
未复制 ST 的链接脚本模板（其条款禁止再分发）。

## 许可

本仓库自有代码以 MIT 许可发布，见 [LICENSE](LICENSE)。
`third_party/` 下的文件保留各自原始许可，不因本仓的 MIT 许可而改变。
