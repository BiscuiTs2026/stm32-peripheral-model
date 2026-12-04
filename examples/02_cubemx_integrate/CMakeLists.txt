add_library(pm_cubemx_integrate_check OBJECT app_pm.c)
target_include_directories(pm_cubemx_integrate_check PRIVATE
    ${PM_ROOT}/include/pm
    ${PM_ROOT}/include
)
target_compile_options(pm_cubemx_integrate_check PRIVATE
    ${PM_CPU_FLAGS} ${PM_WARN_FLAGS}
)
