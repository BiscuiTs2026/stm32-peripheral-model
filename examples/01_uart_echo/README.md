# UART 回显

在仓库根目录运行以下命令。需要 CMake ≥ 3.20、Ninja 和 PATH 上的 `arm-none-eabi-gcc`，或通过 `TOOLCHAIN_ROOT` 指定工具链。

```sh
cmake --preset firmware-examples
cmake --build --preset firmware-examples
```

用 ST-Link 通过 SWD 烧录 `build-arm-examples/examples/01_uart_echo/pm_easy_uart_echo.bin`，Flash 起始地址为 `0x08000000`。以 115200、8N1、无流控打开 Keysking 板上的 CH343 串口，关闭串口终端的本地回显，发送一个字节并检查收到的回显。

`pm_system_poll()` 从主循环调度事件。UART 回调调用 `pm_uart_read()` 读取 RX 环，并尝试把数据写入 TX 环。此示例使用立即返回模式，连续发送大块数据时应检查写入数量和 UART 统计。

## 从克隆到首次回显的计时

在已装好工具链、驱动及烧录工具的 Linux x86_64 环境中，从 `git clone` 开始计时。计入配置、构建、烧录和打开串口的时间，截止于收到第一个回显字节。由三位初次接触本仓的测试者分别从空目录开始，记录墙钟时间并取中位数。
