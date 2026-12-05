# 体积与历史上板记录

## v0.11.0 开发版验收

本轮使用 Keysking STM32F103C8T6、ST-Link 和板载 CH343，串口为 115200 8N1。除该板外，F103CB 与 F103RB 仅做交叉编译。

| 项目 | 本轮记录 |
| --- | --- |
| I2C 裸机 | 32 轮 AHT20 测量与 32 次 NACK 共产生 96 个预期事件，零丢弃。另在 12 次读事务中暂停事件中断，使从机拉低 SDA，再取消事务、清除总线，12 次均恢复并读取 6 字节。`BERR` 分类由主机 mock 覆盖。 |
| ADC | 用板载电位器、NTC 交替填入四个 rank，100 轮完成、零错误。代表性读数为 `2456, 2239, 2449, 2237`。单次模型与扫描互斥，取消后可重新打开，两种模式均可取样。 |
| RTC | 停止仍在供电的备份域中的 LSE，等待 250 ms 后，通过 `pm_rtc_init()` 重新起振，实测 935 ms。10 个备份寄存器保持原值，随后 RTC 在 2.1 s 内增加 2 秒。 |
| 板级与 CubeMX 接入 | 独立模板的 PA6 高低电平经 SWD 读回确认。第二套板级配置将蓝灯逻辑 ID 改为 1、引脚改到 PA7，烧录后两项均读回一致。完整 CubeMX 工程继续通过 USART2 回显和 SWD 热连接。 |
| FreeRTOS | 使用上游 V10.6.2。两个静态任务经 mutex 共享 I2C1，每个任务分别得到 20 次成功、20 次 NACK 与一次 5 ms 超时，测试任务栈水位各剩 172 个字。共享 UART 的输出由一个任务完成。 |
| 构建 | Windows 主机 834 项断言、8 项板级生成器测试通过。Arm GCC 13.3.1 的 F103C8 裸机 demo 使用 31164 B Flash 和 3464 B RAM。FreeRTOS 示例使用 40048 B Flash 和 6864 B RAM。 |

还需实板确认 USART3 和 SPI2 外部回环、ADC 与万用表的电压对照、备份域清零后的首次初始化与断电保时，以及硬件 `BERR` 专项注入。

## Flash/RAM 增量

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
