#include "pm_platform.h"
#include "pm_osal.h"
#include "stm32f1xx_hal.h"
#if defined(PM_OSAL_FREERTOS)
#include "FreeRTOS.h"
#include "task.h"
void xPortSysTickHandler(void);

/* Override when an application supplies its own idle task storage. */
__weak void vApplicationGetIdleTaskMemory(StaticTask_t **task, StackType_t **stack,
                                          uint32_t *stack_words)
{
    static StaticTask_t idle_task;
    static StackType_t idle_stack[configMINIMAL_STACK_SIZE];

    *task = &idle_task;
    *stack = idle_stack;
    *stack_words = configMINIMAL_STACK_SIZE;
}
#endif

/* Clock tree: HSE 8 MHz -> PLL x9 -> SYSCLK 72 MHz,
 * AHB /1 (72 MHz), APB1 /2 (36 MHz), APB2 /1 (72 MHz).
 *
 * The vendored CMSIS SystemInit() only sets the vector table; it does not
 * program the PLL, so without this the core would stay on HSI 8 MHz.
 * If the crystal fails to start we keep HSI 8 MHz instead of blocking boot.
 * HAL_RCC_ClockConfig() re-arms SysTick for the new core clock. */
static void pm_clock_init(void)
{
    RCC_OscInitTypeDef osc = {0};
    RCC_ClkInitTypeDef clk = {0};

    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState       = RCC_HSE_ON;
    osc.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    osc.HSIState       = RCC_HSI_ON;
    osc.PLL.PLLState   = RCC_PLL_ON;
    osc.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLMUL     = RCC_PLL_MUL9;

    if (HAL_RCC_OscConfig(&osc) != HAL_OK) {
        /* HSE or PLL failed: HSI 8 MHz keeps running, SystemCoreClock
         * already says 8 MHz, SysTick stays correct. */
        return;
    }

    clk.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                       | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
    clk.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    clk.APB1CLKDivider = RCC_HCLK_DIV2;
    clk.APB2CLKDivider = RCC_HCLK_DIV1;

    (void)HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_2);
}

void pm_platform_init(void)
{
    HAL_Init();          /* SysTick 1 ms on the reset clock (HSI 8 MHz) */
    pm_clock_init();     /* raises the core to 72 MHz when HSE is present */
    (void)pm_osal_init();
}

uint32_t pm_platform_core_clock(void)
{
    return SystemCoreClock;
}

/* One ISR feeds both time bases. HAL uses its own tick for HAL_Delay and
 * timeouts; the library uses the OSAL counter. They stay coherent because
 * both are incremented here, in the same interrupt. */
void SysTick_Handler(void)
{
    HAL_IncTick();
    pm_osal_tick_inc();
#if defined(PM_OSAL_FREERTOS)
    if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        xPortSysTickHandler();
    }
#endif
}
