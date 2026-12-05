# CubeMX 串口回显

本例使用 Keysking 板载 CH343 连接的 USART2。CubeMX 提供启动文件、链接脚本、时钟配置及 HAL/CMSIS，PM 管理 USART2 的引脚、外设与 NVIC。

1. 在 CubeMX 选择 STM32F103C8Tx 和 CMake，在 **SYS → Debug** 选择 **Serial Wire**，时基保留 SysTick。由 PM 管理的 USART2 留作未配置。
2. 在生成工程的根 `CMakeLists.txt` 中，紧接 `add_subdirectory(cmake/stm32cubemx)` 加入下方配置。CubeMX 的 HAL 须包含 `stm32f1xx_hal_uart.c` 并启用 `HAL_UART_MODULE_ENABLED`。如果工程没有用到其他 UART，可从同版本 STM32CubeF1 包补入源文件，再将宏加到 `stm32cubemx` 接口目标。
3. 在 `main.c` 的 Includes 用户区包含 `app_pm.h`、`pm_osal.h` 和 `#include PM_F1_BOARD_HEADER`。在 `USER CODE BEGIN 2` 调用 `pm_osal_init()`，再调用 `app_pm_init(BOARD_UART_DEBUG, 115200u)` 并检查返回值。循环中调用 `app_pm_step()`。
4. 在 `stm32f1xx_it.c` 的 Includes 用户区包含 `pm_osal.h` 和 `pm_f1_interrupts.h`。在已有 `HAL_IncTick()` 的 SysTick 处理函数里补上 `pm_osal_tick_inc()`。其余转发代码放进 `USER CODE BEGIN 1`。
5. 烧录后打开板载串口，设为 115200、8N1，发送 `A` 应回显 `A`。

```cmake
set(pm_dir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stm32-peripheral-model")
set(PM_HAL_TARGET stm32cubemx)
set(PM_BUILD_PLATFORM OFF)
set(PM_DEFAULT_IRQ_HANDLERS OFF)
set(PM_DEFAULT_HAL_CALLBACKS OFF)
foreach(module SPI I2C ADC ADC_SCAN PWM TONE TRACK ENCODER RELAY MOTOR SERVO RTC BKP)
    set(PM_ENABLE_${module} OFF)
endforeach()
add_subdirectory("${pm_dir}")

set(pm_example "${pm_dir}/examples/02_cubemx_integrate")
target_sources(${CMAKE_PROJECT_NAME} PRIVATE "${pm_example}/app_pm.c")
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${pm_example}")
target_link_libraries(${CMAKE_PROJECT_NAME} pm)
```

```c
void USART2_IRQHandler(void)
{
    pm_f1_usart2_irq();
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *handle)
{
    pm_f1_uart_rx_complete(handle);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *handle)
{
    pm_f1_uart_tx_complete(handle);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *handle)
{
    pm_f1_uart_error(handle);
}
```

开启其他 PM 外设时，同步加入对应 HAL 模块，并把该外设的中断与 HAL 回调接到 `pm_f1_interrupts.h` 声明的对应入口。系统保留每个 IRQ 的单一入口。
