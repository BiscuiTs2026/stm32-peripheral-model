add_executable(pm_easy_uart_echo
    main.c
    ${PM_PLATFORM}/startup_stm32f103xb.s
    ${PM_ROOT}/third_party/cmsis/device/source/system_stm32f1xx.c
)
target_link_libraries(pm_easy_uart_echo PRIVATE pm)
target_compile_options(pm_easy_uart_echo PRIVATE ${PM_WARN_FLAGS} ${PM_OPT_FLAGS})
target_compile_definitions(pm_easy_uart_echo PRIVATE USE_HAL_DRIVER STM32F103xB)
target_link_options(pm_easy_uart_echo PRIVATE
    -Wl,--defsym,PM_FLASH_BYTES=${PM_FLASH_BYTES}
    -T${PM_PLATFORM}/stm32f103c8.ld
    --specs=nano.specs
    --specs=nosys.specs
    -Wl,--gc-sections
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/pm_easy_uart_echo.map
)
set_property(TARGET pm_easy_uart_echo APPEND PROPERTY LINK_DEPENDS
    ${PM_PLATFORM}/stm32f103c8.ld)
add_custom_command(TARGET pm_easy_uart_echo POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:pm_easy_uart_echo>
            $<TARGET_FILE_DIR:pm_easy_uart_echo>/pm_easy_uart_echo.bin
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/pm_easy_uart_echo.bin"
    VERBATIM
)
