cmake_minimum_required(VERSION 3.20)

# Usable both standalone and via add_subdirectory() from another project.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(peripheral_model C ASM)
    set(PM_TOP_LEVEL ON)
else()
    set(PM_TOP_LEVEL OFF)
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(PM_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
set(PM_PLATFORM ${PM_ROOT}/platform/stm32f103)
if(NOT DEFINED PM_CHIP)
    set(PM_CHIP stm32f103c8 CACHE STRING "STM32 chip supported by the bundled platform")
endif()
if(PM_CHIP STREQUAL "stm32f103c8")
    set(PM_FLASH_BYTES 65536)
elseif(PM_CHIP STREQUAL "stm32f103cb" OR PM_CHIP STREQUAL "stm32f103rb")
    set(PM_FLASH_BYTES 131072)
else()
    message(FATAL_ERROR "Unsupported PM_CHIP '${PM_CHIP}'. Choose stm32f103c8, stm32f103cb or stm32f103rb.")
endif()
if(NOT DEFINED PM_BOARD_DIR)
    set(PM_BOARD_DIR "${PM_PLATFORM}" CACHE PATH "Directory containing the PM board files")
endif()
if(NOT DEFINED PM_BOARD_HEADER)
    set(PM_BOARD_HEADER board_f103c8.h CACHE STRING "Board header in PM_BOARD_DIR")
endif()
if(NOT DEFINED PM_BOARD_SOURCE)
    set(PM_BOARD_SOURCE board_f103c8.c CACHE STRING "Board resource table in PM_BOARD_DIR")
endif()
foreach(board_file IN ITEMS ${PM_BOARD_HEADER} ${PM_BOARD_SOURCE})
    if(NOT EXISTS "${PM_BOARD_DIR}/${board_file}")
        message(FATAL_ERROR "PM board file not found: ${PM_BOARD_DIR}/${board_file}")
    endif()
endforeach()
if(NOT DEFINED PM_HAL_TARGET)
    set(PM_HAL_TARGET "" CACHE STRING "Existing target providing STM32F1 HAL and CMSIS")
endif()
option(PM_BUILD_PLATFORM "Provide pm_platform_init and the default SysTick handler" ON)
option(PM_DEFAULT_IRQ_HANDLERS "Provide the default STM32 IRQ entry points" ON)
option(PM_DEFAULT_HAL_CALLBACKS "Provide the default STM32 HAL callback entry points" ON)
option(PM_USE_FREERTOS "Use FreeRTOS for UART and I2C waits" OFF)
option(PM_BUILD_RTOS_EXAMPLE "Build the FreeRTOS UART/I2C example" OFF)

# ---------------------------------------------------------------------------
# Optional peripheral modules.
#
# Preserve the default module set and allow parent projects to opt out.
include(CMakeDependentOption)
set(PM_MODULE_NAMES  spi i2c adc adc_scan pwm tone track encoder relay motor servo rtc bkp)
set(PM_MODULE_SOURCES "")
set(PM_MODULE_DEFS "")
foreach(mod ${PM_MODULE_NAMES})
    string(TOUPPER ${mod} PM_MOD_UPPER)
    set(module_available OFF)
    if(EXISTS "${PM_ROOT}/include/pm/pm_${mod}.h" AND
       EXISTS "${PM_ROOT}/src/core/pm_${mod}.c")
        set(module_available ON)
    endif()
    if(mod STREQUAL "motor" OR mod STREQUAL "servo")
        cmake_dependent_option(PM_ENABLE_${PM_MOD_UPPER}
            "Build the PM ${mod} module" ${module_available} "PM_ENABLE_PWM" OFF)
    else()
        option(PM_ENABLE_${PM_MOD_UPPER} "Build the PM ${mod} module" ${module_available})
    endif()
    if(PM_ENABLE_${PM_MOD_UPPER})
        if(NOT module_available)
            message(FATAL_ERROR "Enabled PM module '${mod}' has missing sources")
        endif()
        list(APPEND PM_MODULE_SOURCES src/core/pm_${mod}.c)
        list(APPEND PM_MODULE_DEFS PM_ENABLE_${PM_MOD_UPPER}=1)
    endif()
endforeach()

set(PM_CPU_FLAGS  -mcpu=cortex-m3 -mthumb -mfloat-abi=soft)
set(PM_WARN_FLAGS -Wall -Wextra -Wshadow -Wundef
                  -Werror=implicit-function-declaration)
set(PM_OPT_FLAGS  -Os -g3 -ffunction-sections -fdata-sections)

if(PM_USE_FREERTOS)
    if(NOT DEFINED PM_FREERTOS_CONFIG_DIR)
        set(PM_FREERTOS_CONFIG_DIR "${PM_ROOT}/examples/04_freertos" CACHE PATH "Directory containing FreeRTOSConfig.h")
    endif()
    if(NOT EXISTS "${PM_FREERTOS_SOURCE_DIR}/tasks.c" OR
       NOT EXISTS "${PM_FREERTOS_SOURCE_DIR}/portable/GCC/ARM_CM3/port.c" OR
       NOT EXISTS "${PM_FREERTOS_CONFIG_DIR}/FreeRTOSConfig.h")
        message(FATAL_ERROR "Set PM_FREERTOS_SOURCE_DIR to a FreeRTOS kernel tree and PM_FREERTOS_CONFIG_DIR to its configuration directory")
    endif()
    add_library(pm_freertos_kernel STATIC
        "${PM_FREERTOS_SOURCE_DIR}/list.c"
        "${PM_FREERTOS_SOURCE_DIR}/queue.c"
        "${PM_FREERTOS_SOURCE_DIR}/tasks.c"
        "${PM_FREERTOS_SOURCE_DIR}/portable/GCC/ARM_CM3/port.c"
    )
    target_include_directories(pm_freertos_kernel PUBLIC
        "${PM_FREERTOS_CONFIG_DIR}"
        "${PM_FREERTOS_SOURCE_DIR}/include"
        "${PM_FREERTOS_SOURCE_DIR}/portable/GCC/ARM_CM3"
    )
    target_compile_options(pm_freertos_kernel PRIVATE ${PM_CPU_FLAGS} ${PM_OPT_FLAGS})
endif()

# ------------------------------------------------------------------------ HAL
if(PM_HAL_TARGET)
    if(NOT TARGET ${PM_HAL_TARGET})
        message(FATAL_ERROR "PM_HAL_TARGET '${PM_HAL_TARGET}' must be defined before adding PM")
    endif()
    add_library(pm_hal INTERFACE)
    target_link_libraries(pm_hal INTERFACE ${PM_HAL_TARGET})
else()
add_library(pm_hal STATIC
    third_party/stm32f1xx_hal/src/stm32f1xx_hal.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_adc.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_adc_ex.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_cortex.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_dma.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_flash.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_flash_ex.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_gpio.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_gpio_ex.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_i2c.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_pwr.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_rcc.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_rcc_ex.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_spi.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_tim.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_tim_ex.c
    third_party/stm32f1xx_hal/src/stm32f1xx_hal_uart.c
)
target_include_directories(pm_hal
    PUBLIC  ${PM_ROOT}/third_party/stm32f1xx_hal/inc
            ${PM_ROOT}/third_party/cmsis/device/include
            ${PM_ROOT}/third_party/cmsis/include
            ${PM_BOARD_DIR} ${PM_PLATFORM}
)
target_compile_definitions(pm_hal PUBLIC
    USE_HAL_DRIVER
    STM32F103xB
)
# Vendor code is compiled without our warning policy on purpose.
target_compile_options(pm_hal PRIVATE
    ${PM_CPU_FLAGS} -Os -g -ffunction-sections -fdata-sections -w)
endif()

# ---------------------------------------------------------------- core model
add_library(pm_core STATIC
    src/core/pm_err.c
    src/core/pm_event.c
    src/core/pm_ringbuf.c
    src/core/pm_gpio.c
    src/core/pm_uart.c
    src/common/pm_pwm_math.c
    src/common/pm_time.c
    src/common/pm_timer.c
    ${PM_MODULE_SOURCES}
)
target_include_directories(pm_core PUBLIC ${PM_ROOT}/include/pm ${PM_ROOT}/include)
target_compile_definitions(pm_core PUBLIC ${PM_MODULE_DEFS})
if(PM_USE_FREERTOS)
    target_compile_definitions(pm_core PUBLIC PM_OSAL_FREERTOS=1)
endif()
if(PM_CONFIG_HEADER)
    target_compile_definitions(pm_core PUBLIC PM_CONFIG_HEADER="${PM_CONFIG_HEADER}")
endif()
target_compile_options(pm_core PRIVATE
    ${PM_CPU_FLAGS} ${PM_WARN_FLAGS} ${PM_OPT_FLAGS})

# ---------------------------------------------------------------------- OSAL
add_library(pm_osal STATIC
    src/osal/pm_osal_port_cm3.c
)
target_include_directories(pm_osal
    PUBLIC  ${PM_ROOT}/include/pm ${PM_ROOT}/include
)
target_link_libraries(pm_osal PRIVATE pm_hal)
target_compile_definitions(pm_osal PRIVATE
    STM32F103xB
)
target_compile_options(pm_osal PRIVATE
    ${PM_CPU_FLAGS} ${PM_WARN_FLAGS} ${PM_OPT_FLAGS})
if(PM_USE_FREERTOS)
    target_sources(pm_osal PRIVATE src/osal/pm_osal_freertos.c)
    target_compile_definitions(pm_osal PUBLIC PM_OSAL_FREERTOS=1)
    if(PM_CONFIG_HEADER)
        target_compile_definitions(pm_osal PRIVATE PM_CONFIG_HEADER="${PM_CONFIG_HEADER}")
    endif()
    target_link_libraries(pm_osal PUBLIC pm_freertos_kernel)
endif()

# -------------------------------------------------------- STM32F1 port + board
add_library(pm_board INTERFACE)
target_include_directories(pm_board INTERFACE "${PM_BOARD_DIR}")
target_compile_definitions(pm_board INTERFACE PM_F1_BOARD_HEADER="${PM_BOARD_HEADER}")

add_library(pm_port_stm32f1 STATIC
    src/port/stm32f1/pm_port_stm32f1.c
    src/port/stm32f1/pm_port_stm32f1_adc.c
    src/port/stm32f1/pm_port_stm32f1_encoder.c
    src/port/stm32f1/pm_port_stm32f1_i2c.c
    src/port/stm32f1/pm_port_stm32f1_rtc.c
    src/port/stm32f1/pm_port_stm32f1_spi.c
    src/port/stm32f1/pm_port_stm32f1_timers.c
    src/port/stm32f1/pm_port_stm32f1_uart.c
    "${PM_BOARD_DIR}/${PM_BOARD_SOURCE}"
)
if(PM_BUILD_PLATFORM)
    target_sources(pm_port_stm32f1 PRIVATE ${PM_PLATFORM}/pm_platform.c)
endif()
target_include_directories(pm_port_stm32f1
    PUBLIC  ${PM_ROOT}/include/pm ${PM_ROOT}/include
    PRIVATE ${PM_ROOT}/src/port/stm32f1
)
if(PM_BUILD_PLATFORM)
    target_include_directories(pm_board INTERFACE ${PM_PLATFORM})
endif()
target_compile_definitions(pm_port_stm32f1 PRIVATE
    PM_F1_DEFAULT_IRQ_HANDLERS=$<BOOL:${PM_DEFAULT_IRQ_HANDLERS}>
    PM_F1_DEFAULT_HAL_CALLBACKS=$<BOOL:${PM_DEFAULT_HAL_CALLBACKS}>
)
target_compile_options(pm_port_stm32f1 PRIVATE
    ${PM_CPU_FLAGS} ${PM_WARN_FLAGS} ${PM_OPT_FLAGS})
target_link_libraries(pm_port_stm32f1 PUBLIC pm_core pm_hal pm_board pm_osal)

# ------------------------------------------------------------ aggregate target
# One-line integration for a host project:
#     add_subdirectory(stm32-peripheral-model)
#     target_link_libraries(app PRIVATE pm)
# `pm` carries every usage requirement (headers, defines, CPU flags) and brings
# the HAL/CMSIS objects along through pm_hal. The consumer still owns its startup
# file, linker script and main().
add_library(pm INTERFACE)
target_include_directories(pm INTERFACE
    ${PM_ROOT}/include/pm
    ${PM_ROOT}/include
)
target_compile_definitions(pm INTERFACE USE_HAL_DRIVER STM32F103xB)
target_compile_options(pm INTERFACE ${PM_CPU_FLAGS})
# The CPU flags must also reach the link line: without them the linker reads
# Thumb objects as ARM and fails with "Unknown destination type (ARM/Thumb)".
target_link_options(pm INTERFACE ${PM_CPU_FLAGS})
# pm_core and the port call each other; a linker group removes the ordering
# question without listing any archive twice (CMake de-duplicates repeats).
target_link_libraries(pm INTERFACE
    -Wl,--start-group pm_port_stm32f1 pm_core pm_osal pm_hal -Wl,--end-group)

# ------------------------------------------------------------------- firmware
if(PM_TOP_LEVEL)
    set(PM_DEMO_DEFAULT ON)
else()
    set(PM_DEMO_DEFAULT OFF)
endif()
option(PM_BUILD_DEMO "Build the F103C8 demo firmware (pm_f103_demo)" ${PM_DEMO_DEFAULT})
if(PM_BUILD_DEMO)
if(NOT PM_BUILD_PLATFORM OR NOT PM_DEFAULT_IRQ_HANDLERS OR NOT PM_DEFAULT_HAL_CALLBACKS)
    message(FATAL_ERROR "The bundled demo requires the default platform, IRQ handlers and HAL callbacks")
endif()
add_executable(pm_f103_demo
    src/app/main.c
    platform/stm32f103/startup_stm32f103xb.s
    third_party/cmsis/device/source/system_stm32f1xx.c
)
target_include_directories(pm_f103_demo PRIVATE
    ${PM_ROOT}/include/pm ${PM_ROOT}/include
    ${PM_PLATFORM}
)
target_compile_options(pm_f103_demo PRIVATE
    ${PM_CPU_FLAGS} ${PM_WARN_FLAGS} ${PM_OPT_FLAGS})
target_compile_definitions(pm_f103_demo PRIVATE
    USE_HAL_DRIVER
    STM32F103xB
)
# pm_core calls pm_port_get() and the port calls back into pm_core, so the
# static libraries are linked as a group instead of relying on a strict order.
target_link_libraries(pm_f103_demo PRIVATE
    -Wl,--start-group
    pm_port_stm32f1
    pm_core
    pm_osal
    pm_hal
    -Wl,--end-group
)

target_link_options(pm_f103_demo PRIVATE
    ${PM_CPU_FLAGS}
    -Wl,--defsym,PM_FLASH_BYTES=${PM_FLASH_BYTES}
    -T${PM_PLATFORM}/stm32f103c8.ld
    --specs=nano.specs
    --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/pm_f103_demo.map
    -Wl,--print-memory-usage
)

add_custom_command(TARGET pm_f103_demo POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:pm_f103_demo>
            $<TARGET_FILE_DIR:pm_f103_demo>/pm_f103_demo.bin
    COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:pm_f103_demo>
            $<TARGET_FILE_DIR:pm_f103_demo>/pm_f103_demo.hex
    COMMAND ${CMAKE_SIZE} $<TARGET_FILE:pm_f103_demo>
    COMMENT "Generating .bin/.hex and reporting size"
)
endif() # PM_BUILD_DEMO

option(PM_BUILD_EXAMPLES "Build pm_easy examples" OFF)
if(PM_BUILD_EXAMPLES)
    if(NOT PM_BUILD_PLATFORM OR NOT PM_DEFAULT_IRQ_HANDLERS OR NOT PM_DEFAULT_HAL_CALLBACKS)
        message(FATAL_ERROR "The bundled UART example requires the default platform, IRQ handlers and HAL callbacks")
    endif()
    add_subdirectory(examples/01_uart_echo)
    add_subdirectory(examples/02_cubemx_integrate)
endif()

if(PM_BUILD_RTOS_EXAMPLE)
    if(NOT PM_USE_FREERTOS OR NOT PM_ENABLE_I2C OR NOT PM_BUILD_PLATFORM OR
       NOT PM_DEFAULT_IRQ_HANDLERS OR NOT PM_DEFAULT_HAL_CALLBACKS)
        message(FATAL_ERROR "The FreeRTOS example requires I2C and the default F103 platform, IRQs and callbacks")
    endif()
    add_subdirectory(examples/04_freertos)
endif()
