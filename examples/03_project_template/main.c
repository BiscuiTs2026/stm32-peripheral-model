#include "pm_gpio.h"
#include "pm_osal.h"
#include "pm_platform.h"
#include PM_F1_BOARD_HEADER

int main(void)
{
    const pm_gpio_pin_t led = { .id = BOARD_GPIO_LED_BLUE };
    const pm_gpio_cfg_t output = {
        .dir = PM_GPIO_DIR_OUT,
        .pull = PM_GPIO_PULL_NONE,
        .speed = PM_GPIO_SPEED_LOW,
        .initial_level = PM_GPIO_LEVEL_LOW,
    };
    pm_gpio_level_t level = PM_GPIO_LEVEL_HIGH;

    pm_platform_init();
    if (pm_gpio_configure(led, &output) != PM_OK) {
        for (;;) {}
    }
    for (;;) {
        (void)pm_gpio_write(led, level);
        pm_osal_delay_ms(250u);
        level = (level == PM_GPIO_LEVEL_LOW) ? PM_GPIO_LEVEL_HIGH : PM_GPIO_LEVEL_LOW;
    }
}
