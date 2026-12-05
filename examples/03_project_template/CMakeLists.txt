cmake_minimum_required(VERSION 3.20)
project(pm_project_template C ASM)

set(PM_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." CACHE PATH "Path to stm32-peripheral-model")
set(PM_BUILD_DEMO OFF)
set(PM_BUILD_EXAMPLES OFF)
set(APP_STARTUP "${PM_SOURCE_DIR}/platform/stm32f103/startup_stm32f103xb.s" CACHE FILEPATH "Startup assembly")
set(APP_LINKER_SCRIPT "${PM_SOURCE_DIR}/platform/stm32f103/stm32f103c8.ld" CACHE FILEPATH "Linker script")
set(APP_SYSTEM_SOURCE "${PM_SOURCE_DIR}/third_party/cmsis/device/source/system_stm32f1xx.c" CACHE FILEPATH "CMSIS system source")

add_subdirectory("${PM_SOURCE_DIR}" pm)
add_executable(pm_template main.c "${APP_STARTUP}" "${APP_SYSTEM_SOURCE}")
target_link_libraries(pm_template PRIVATE pm)
target_compile_options(pm_template PRIVATE -ffunction-sections -fdata-sections)
target_link_options(pm_template PRIVATE "-T${APP_LINKER_SCRIPT}"
    --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections)
set_property(TARGET pm_template APPEND PROPERTY LINK_DEPENDS "${APP_LINKER_SCRIPT}")
add_custom_command(TARGET pm_template POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:pm_template>
            $<TARGET_FILE_DIR:pm_template>/pm_template.bin
    VERBATIM)
