# FreeRTOS UART 与 I2C 示例

两个静态任务通过一个带优先级继承的 mutex 共享 I2C1。每个任务先暂停 I2C 的事件和错误中断，验证 5 ms 超时，再读板载 AHT20 并检查对不存在地址的 NACK。只有一个任务向 USART2 写报告。

```sh
git clone --depth 1 --branch V10.6.2 https://github.com/FreeRTOS/FreeRTOS-Kernel.git build-freertos-kernel
cmake -S . -B build-freertos -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=cmake/arm-gcc-toolchain.cmake \
  -DPM_FREERTOS_SOURCE_DIR="$PWD/build-freertos-kernel" \
  -DPM_USE_FREERTOS=ON -DPM_BUILD_RTOS_EXAMPLE=ON -DPM_BUILD_DEMO=OFF
cmake --build build-freertos
```

将 `build-freertos/examples/04_freertos/pm_f103_freertos.bin` 烧录到 Keysking F103C8。上电后在 115200 8N1 串口读取两行报告，每行应有 `AHT20=20 NACK=20 timeout_ms=5`，并显示任务栈的剩余水位。

已有工程可通过 `PM_FREERTOS_CONFIG_DIR` 使用自己的 `FreeRTOSConfig.h`。该后端使用 1 kHz SysTick、静态信号量和 `xTaskGetSchedulerState()`。自管向量表时给 FreeRTOS 提供 SVC/PendSV 入口，在运行中的 SysTick 里分别更新 HAL 滴答、`pm_osal_tick_inc()` 和 `xPortSysTickHandler()`。UART 和 I2C 的抢占优先级必须允许调用该端口的 `FromISR` API，示例两者均用 5。示例指定任务 0 独占 UART 输出和 I2C 事件消费。应用为每条共享总线提供一个 mutex，以覆盖事务、事件消费和恢复的整个周期。
