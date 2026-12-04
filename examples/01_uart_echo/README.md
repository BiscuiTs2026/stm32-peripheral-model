# 第一次在 Keysking 板上跑 UART 回显

目标是让电脑发出一个 `A`，板子再把同一个 `A` 送回来。下面用 Windows 举例。

## 准备工具和板子

| 需要什么 | 用来做什么 |
| --- | --- |
| [CMake 3.20 或更新](https://cmake.org/download/)和 [Ninja](https://github.com/ninja-build/ninja/releases) | 根据仓库的构建配置生成固件。 |
| [Arm GNU Toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) | 把 C 代码编译成板子能运行的程序。选择与电脑系统匹配的 `arm-none-eabi` 裸机工具链。 |
| Keysking STM32F103C8T6、ST-Link 和 USB 数据线 | ST-Link 把固件写进芯片。开发板的 USB 数据线连接板载 CH343 串口，让电脑能收发字符。 |
| [STM32CubeProgrammer](https://www.st.com/en/development-tools/stm32cubeprog.html)和串口终端（例如 [Tera Term](https://teratermproject.github.io/)） | 前者负责烧录，后者负责发送字符和查看回显。 |

打开 [仓库首页](../../README.md#快速开始) 下载源码。Windows 上进入包含 `CMakePresets.json` 的文件夹，在资源管理器地址栏输入 `powershell` 并按 Enter。先确认三个命令都能显示版本。

```powershell
cmake --version
ninja --version
arm-none-eabi-gcc --version
```

如果提示找不到命令，把对应程序所在的目录加入 Windows 的 `Path`，然后重新打开 PowerShell。对于 Arm 工具链，使用包含 `arm-none-eabi-gcc.exe` 的 `bin` 目录。已有工具链也可以指定 `TOOLCHAIN_ROOT`，具体见 [构建说明](../../README.md#构建)。

## 1. 生成固件

在刚才打开的 PowerShell 中逐条运行。固件就是要写进开发板的程序文件。

```sh
cmake --preset firmware-examples
cmake --build --preset firmware-examples
```

编译完成后，在仓库根目录下找到这个文件。

```text
build-arm-examples/examples/01_uart_echo/pm_easy_uart_echo.bin
```

## 2. 用 ST-Link 烧录

烧录会改写板子的 Flash。需要保留板子原来的程序时，先备份。

1. 断电接线，按板子和探针的丝印或手册连接 `SWDIO`、`SWCLK` 和 `GND`。探针需要目标电压参考时，按探针手册接 `VTref`。接好后给板子供电，并将 ST-Link 接到电脑。
2. 打开 STM32CubeProgrammer，接口选择 **ST-LINK**，端口选择 **SWD**，点 **Connect**。
3. 打开 **Erasing & Programming**，选中刚构建的 `pm_easy_uart_echo.bin`，将 **Start address** 设为 `0x08000000`。勾选 **Verify programming**，再点 **Start Programming**。
4. 等待烧录和校验成功，按开发板上的复位键。菜单说明见 [STM32CubeProgrammer 用户手册](https://www.st.com/resource/en/user_manual/dm00403500.pdf#page=37)。

## 3. 看见第一个回显

1. 用 USB 数据线把开发板的板载串口接到电脑。在 Windows 的**设备管理器 → 端口（COM 和 LPT）**中找到 CH343 对应的端口，例如 `COM9`。使用自己电脑上显示的编号。
2. 打开串口终端，选择这个 COM 端口，设为 **115200 波特、8 数据位、无校验、1 停止位、无流控**（简写为 115200、8N1）。关闭**本地回显**，这样终端显示的字符就是板子发回来的。
3. 在终端里输入 `A`。看到一个 `A` 就跑通了。刚打开终端时屏幕可以是空白，因为这个示例收到字节才回显。

| 卡在哪里 | 先检查什么 |
| --- | --- |
| 编译提示找不到工具或 preset | 在包含 `CMakePresets.json` 的目录运行命令，并确认三个版本查询都成功。 |
| STM32CubeProgrammer 连不上 | 确认选的是 ST-LINK 与 SWD，板子已供电，SWD 接线（`SWDIO`、`SWCLK`、`GND`）与丝印一致。 |
| 电脑没有显示 COM 端口 | 检查 USB 线能否传数据，并在设备管理器重新查看。需要驱动时从 [WCH 的 CH343 页面](https://www.wch.cn/products/CH343.html) 获取。 |
| COM 端口打不开或发送后无回显 | 先关闭其他占用该端口的程序，再核对 COM 编号和 115200、8N1。确认烧录的是 `pm_easy_uart_echo.bin`，复位后再发 `A`。 |

## 从回显改成自己的程序

打开 [main.c](main.c)，先看三个位置。

- `PM_UART_DEF` 和 `PM_UART_INIT` 为串口准备缓冲，并初始化板上的调试串口。
- 主循环反复调用 `pm_system_poll()`。有串口事件时，它会调用 `on_console()`。
- `on_console()` 用 `pm_uart_read()` 读到字节，再用 `pm_uart_write()` 发回去。可以先把发回的内容换成自己的固定回复，再重新构建和烧录。

示例使用立即返回模式。连续发送大量数据时，应用需要检查实际写入数量和 UART 统计。

## 从克隆到首次回显的计时

在已装好工具链、驱动及烧录工具的 Linux x86_64 环境中，从 `git clone` 开始计时。计入配置、构建、烧录和打开串口的时间，截止于收到第一个回显字节。由三位初次接触本仓的测试者分别从空目录开始，记录墙钟时间并取中位数。
