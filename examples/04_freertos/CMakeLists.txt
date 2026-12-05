add_executable(pm_f103_freertos
    main.c
    ${PM_PLATFORM}/startup_stm32f103xb.s
    ${PM_ROOT}/third_party/cmsis/device/source/system_stm32f1xx.c
)
target_link_libraries(pm_f103_freertos PRIVATE pm)
target_compile_options(pm_f103_freertos PRIVATE ${PM_WARN_FLAGS} ${PM_OPT_FLAGS})
target_link_options(pm_f103_freertos PRIVATE
    -Wl,--defsym,PM_FLASH_BYTES=${PM_FLASH_BYTES}
    -T${PM_PLATFORM}/stm32f103c8.ld
    --specs=nano.specs --specs=nosys.specs
    -Wl,--gc-sections,--print-memory-usage
)
set_property(TARGET pm_f103_freertos APPEND PROPERTY LINK_DEPENDS
    "${PM_PLATFORM}/stm32f103c8.ld")
add_custom_command(TARGET pm_f103_freertos POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:pm_f103_freertos>
            $<TARGET_FILE_DIR:pm_f103_freertos>/pm_f103_freertos.bin
    VERBATIM
)
