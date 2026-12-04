# CubeMX 集成片段

根目录的 `firmware-examples` preset 会编译 `pm_cubemx_integrate_check` 对象目标。集成片段由 CubeMX 工程自己的入口调用。

1. 将本仓的 `include/pm/`、`src/core/`、`src/common/`、`src/osal/`、`src/port/stm32f1/` 和 `platform/stm32f103/` 的板级头与生成的 `board_f103c8.c`纳入工程的源文件和头文件路径。使用 CubeMX 的启动文件、链接脚本和芯片与 HAL 配置。CubeMX 提供平台启动时，不编译仓库的 `pm_platform.c`。
2. 使用 CubeMX 的 HAL/CMSIS 与板级时钟配置，保证 SysTick 每毫秒调用一次 `pm_osal_tick_inc()`。USART2 的引脚、外设、NVIC 和 IRQ handler 由 PM port 管理，避免 CubeMX 为同一资源生成初始化或处理函数。其他已启用的 PM 外设同样要有唯一 IRQ handler。
3. 把 `app_pm.c` 和 `app_pm.h` 加入工程。在 CubeMX `main.c` 的 `USER CODE BEGIN 2` 中调用 `app_pm_init(BOARD_UART_DEBUG, 115200u)` 并检查返回值。在使用其他板时传入该板的逻辑 UART ID。
4. 在 `while (1)` 的用户代码段中调用 `app_pm_step()`，在应用回调中通过 `pm_uart_read()` 消费接收数据。
