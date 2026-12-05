# STM32F1 外设通用模型

这是一套 STM32F1 C 外设库，默认使用裸机时基，也可接入 FreeRTOS。应用通过统一的 `pm_*` 接口使用 GPIO、UART、I2C、SPI、ADC、PWM 等外设。仓库附带 Keysking STM32F103C8T6 的板级配置、可烧录示例和主机测试。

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

当前开发版配套 STM32F103C8T6（72 MHz、20 KB RAM、64 KB Flash）。变更和升级注意事项见 [变更记录](docs/02-changelog.md)。

- 驱动 GPIO、UART、SPI（主机全双工）、I2C（主机，可选错误分类计数）、ADC（单次采样与 DMA 多通道扫描）、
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

## 验证状态

| 项目 | 当前结果 |
| --- | --- |
| 主机单测 | 834 项断言通过，板级生成器 8 项回归测试通过 |
| 交叉编译 | F103C8、F103CB、F103RB 构建通过 |
| UART / CubeMX | Keysking F103C8 的 USART2 回显通过。CubeMX 工程使用自己的 HAL、时基和中断入口 |
| I2C | AHT20 测量、NACK、主动取消和 SDA 卡住恢复已上板 |
| ADC | 板载电位器和 NTC 完成 100 次 DMA 扫描，另验证了与单次 ADC 的互斥 |
| RTC | 实板 LSE 停振后重新起振实测 935 ms，10 个备份寄存器保持原值 |
| FreeRTOS | 两个任务各成功完成 20 次 AHT20 读取、20 次 NACK，并各在 5 ms 触发 I2C 超时 |
| 分层检查 | 0 ERROR / 23 WARN |

本轮原始结果、其他外设的历史验证范围和体积变化见 [上板记录](docs/06-board-history.md)。

### 待完成事项

- [ ] 在 Keysking F103C8 上接线验证 USART3 和 SPI2 的外部回环。
- [ ] 用万用表分别测量电位器和 NTC 输入电压，与 ADC 换算结果对照。
- [ ] 实测 RTC 备份域清零后的首次初始化，以及主电源断开时的保时。
- [ ] 上板注入 I2C 总线错误（`BERR`），验证错误分类和恢复。主机 mock 已覆盖错误分类。
- [ ] 在 F103CB 和 F103RB 实板上验证运行。
- [ ] 有 STM32F4 实板后，开展移植和上板验证。
- [ ] 发布 `v0.11.0`。当前仍为开发版，变更与升级说明见 [变更记录](docs/02-changelog.md)。

## 目录与职责

```
docs/00-contract.md     接口契约（规范，先读这个）
docs/01-layering.md     目录、依赖、时序、移植
docs/02-changelog.md    结构性变更记录与文件移动留痕
docs/03-boardgen.md     板级生成与校验
include/pm/             公共模型接口和可选 STM32F1 中断转发头
include/pm/pm_easy.h    静态 UART 声明与事件泵
src/core/               与硬件无关的模型（可在主机编译）
src/common/             与硬件无关的纯逻辑（时基数学、定时器仲裁、日历换算），任何层可依赖
src/osal/               Cortex-M3 时基、临界区和可选 FreeRTOS 等待
src/port/stm32f1/       按外设拆分的 HAL 后端、向量转发与 pm_port_get()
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
换板时在 `add_subdirectory()` 前设置 `PM_BOARD_DIR`，生成文件名改变时同时设置 `PM_BOARD_HEADER` 和 `PM_BOARD_SOURCE`。
`PM_CHIP` 支持 `stm32f103c8`、`stm32f103cb` 和 `stm32f103rb`。STM32F1 端口目前按硬件实例编号，具体引脚由板级表决定。
可用 `PM_ENABLE_I2C` 等 CMake 选项裁剪模块，关闭 PWM 时电机和舵机也会关闭。
需要调整队列深度或 IRQ 抢占优先级时，将应用配置头的绝对路径传给 `PM_CONFIG_HEADER`，宏名见 [pm_config.h](include/pm/pm_config.h)。
外部 HAL、启动文件和中断接入见 [CubeMX 示例](examples/02_cubemx_integrate)。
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
输出形如 `834 checks, 0 failure(s)`，退出码 0 表示全过。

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

`CHECK` 宏自己计数，失败时打印文件名与行号；断言总数变化时同步更新 README 里的断言数（当前 834）。

---

## 用法

- [每个外设的最小用法](docs/05-peripheral-examples.md)
- [可独立构建的 GPIO 工程模板](examples/03_project_template)
- [裸机 UART 回显](examples/01_uart_echo)
- [CubeMX 接入](examples/02_cubemx_integrate)
- [FreeRTOS UART / I2C 双任务](examples/04_freertos)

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

当前基线为 **0 ERROR / 23 WARN**。其中 11 条来自端口包含组件接口，另外 12 条是 IRQ 中调用组件钩子。ADC DMA 引入了扫描组件头和完成、错误两个钩子。

**v0.5 修过一次真实的越层**：PWM 时基数学（`pm_pwm_timing_*`）与定时器仲裁（`pm_timer_*`）
原先放在 `src/core/`（components），而端口必须直调它们，检查器报了 6 条 ERROR。
修法是把契约头（`pm_pwm_math.h`、`pm_timer.h`）与实现（`src/common/`）判为 `common`，
不是加转发函数。这 6 条当时只在工作树里、尚未提交；一旦提交，layering 作业会因退出码 1
而失败——说明门禁有效，`ci.yml` 无需改动。

角色清单跳过第三方代码、构建目录和独立示例的入口。库和项目主入口仍由检查器扫描。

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
  不提供闹钟、唤醒、亚秒读回，掉电走时待验证；
- 本仓 STM32F1 端口支持 ADC1 单次采样与 DMA 扫描，两种模式互斥。DMA 每次处理一次序列，最多四个 rank，共用一个采样周期；
- PWM 只做比较输出（PWM 模式 1）；同一 TIM 的通道共享周期，TIM2 两路电机必须同频；
  本板 TIM4 只开舵机一路（蜂鸣器走 TIM3 软件音调，不占 TIM4）；通道配置已上板；
  舵机负载已人工验收通过（板端 §140），机械角度未仪器测量（见 [历史上板记录](docs/06-board-history.md)）；
- 软件音调只做单音方波，不做包络/音量/多音混合；每 10 µs 一次更新中断，满频 5 kHz 时
  中断率约 100 kHz；本板 PB9 没有 PWM 通道，仅板级表另行加回时才与音调按引脚互斥；
  未上板，声学未验证；
- 循迹只做单路数字量，不做多路阵列、阈值自适应与去抖；与 SPI2 在 PB14 上互斥；
  已随板端固件集成，但只验到编译与命令回包（见 [历史上板记录](docs/06-board-history.md)）；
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
- I2C 只做主机、7 位地址、无 DMA。总线恢复适用于单主机，SCL 或 SDA 持续被拉低时返回 `PM_ERR_BUS`；
  错误分类（AF/BERR/超时等）是可选功能、默认关闭，关闭时一律 `PM_ERR_IO`；
  AHT20（7 位地址 0x38）已验证命令触发型时序，板载 OLED（0x3D）已确认总线应答，显示功能待验证；
- UART 目前是逐字节中断，尚未提供 DMA + 空闲中断的接收路径；
- 默认构建现有外设模块。可将不用的 `PM_ENABLE_*` 设为 OFF，GPIO 与 UART 始终提供；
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
