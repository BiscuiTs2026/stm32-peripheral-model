#include "pm_port_stm32f1.h"
#include "pm_f1_interrupts.h"
#include "pm_config.h"
#include "pm_encoder.h"
#include <string.h>

#if defined(PM_ENABLE_ENCODER)
/* --------------------------------------------------------------- ENCODER */


typedef struct {
    uint8_t       opened;
    pm_encoder_t *owner;
} pm_f1_encoder_t;

static pm_f1_encoder_t s_encoder[PM_F1_ENCODER_COUNT];

static uint8_t encoder_read_ab(const pm_f1_encoder_pins_t *pins)
{
    uint8_t a = (HAL_GPIO_ReadPin(pins->a_port, pins->a_pin) == GPIO_PIN_SET)
                    ? 1u : 0u;
    uint8_t b = (HAL_GPIO_ReadPin(pins->b_port, pins->b_pin) == GPIO_PIN_SET)
                    ? 1u : 0u;

    return (uint8_t)((a << 1) | b);
}

static pm_err_t f1_encoder_open(void *ctx, pm_encoder_t *e,
                                const pm_encoder_cfg_t *cfg,
                                uint8_t *initial_ab)
{
    const pm_f1_encoder_ctx_t  *c = (const pm_f1_encoder_ctx_t *)ctx;
    const pm_f1_encoder_pins_t *pins;
    GPIO_InitTypeDef            init;

    if ((c == NULL) || (e == NULL) || (cfg == NULL) || (initial_ab == NULL)) {
        return PM_ERR_NULL;
    }
    if ((cfg->hw_id >= PM_F1_ENCODER_COUNT) || (cfg->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }
    if (s_encoder[cfg->hw_id].opened != 0u) {
        return PM_ERR_BUSY;
    }

    pins = &c->pins[cfg->hw_id];
    if ((pins->a_port == NULL) || (pins->a_pin == 0u) ||
        (pins->b_port == NULL) || (pins->b_pin == 0u)) {
        return PM_ERR_PARAM;
    }
    /* Validate the optional button before touching any pin, so a rejected
     * request leaves the A/B inputs untouched. */
    if ((cfg->has_button != 0u) &&
        ((pins->button_port == NULL) || (pins->button_pin == 0u))) {
        return PM_ERR_PARAM;
    }

    pm_f1_gpio_clock_enable(pins->a_port);
    pm_f1_gpio_clock_enable(pins->b_port);
    init.Mode  = GPIO_MODE_IT_RISING_FALLING;
    init.Pull  = GPIO_PULLUP;     /* open-collector encoder */
    init.Speed = GPIO_SPEED_FREQ_LOW;
    init.Pin   = pins->a_pin;
    HAL_GPIO_Init(pins->a_port, &init);
    init.Pin   = pins->b_pin;
    HAL_GPIO_Init(pins->b_port, &init);

    if (cfg->has_button != 0u) {
        /* KY-040 SW closes to GND; the pull-up is what defines "pressed". */
        pm_f1_gpio_clock_enable(pins->button_port);
        init.Mode  = GPIO_MODE_INPUT;
        init.Pull  = GPIO_PULLUP;
        init.Speed = GPIO_SPEED_FREQ_LOW;
        init.Pin   = pins->button_pin;
        HAL_GPIO_Init(pins->button_port, &init);
    }

    /* Drop any stale pending bit before the interrupt is enabled. */
    EXTI->PR = (uint32_t)(pins->a_pin | pins->b_pin);
    HAL_NVIC_SetPriority(pins->irqn, PM_F1_ENCODER_IRQ_PRIORITY, 0u);
    HAL_NVIC_EnableIRQ(pins->irqn);

    s_encoder[cfg->hw_id].owner  = e;
    s_encoder[cfg->hw_id].opened = 1u;

    *initial_ab = encoder_read_ab(pins);
    return PM_OK;
}

static void f1_encoder_close(void *ctx, pm_encoder_t *e)
{
    const pm_f1_encoder_ctx_t *c = (const pm_f1_encoder_ctx_t *)ctx;

    if ((c == NULL) || (e == NULL) || (e->hw_id >= PM_F1_ENCODER_COUNT) ||
        (e->hw_id >= c->count)) {
        return;
    }
    if (s_encoder[e->hw_id].opened == 0u) {
        return;
    }

    HAL_NVIC_DisableIRQ(c->pins[e->hw_id].irqn);
    HAL_GPIO_DeInit(c->pins[e->hw_id].a_port, c->pins[e->hw_id].a_pin);
    HAL_GPIO_DeInit(c->pins[e->hw_id].b_port, c->pins[e->hw_id].b_pin);
    if (e->has_button != 0u) {
        HAL_GPIO_DeInit(c->pins[e->hw_id].button_port,
                        c->pins[e->hw_id].button_pin);
    }

    s_encoder[e->hw_id].owner  = NULL;
    s_encoder[e->hw_id].opened = 0u;
}

static pm_err_t f1_encoder_read_button(void *ctx, pm_encoder_t *e,
                                       bool *pressed)
{
    const pm_f1_encoder_ctx_t  *c = (const pm_f1_encoder_ctx_t *)ctx;
    const pm_f1_encoder_pins_t *pins;

    if ((c == NULL) || (e == NULL) || (pressed == NULL)) {
        return PM_ERR_NULL;
    }
    if ((e->hw_id >= PM_F1_ENCODER_COUNT) || (e->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }
    pins = &c->pins[e->hw_id];
    if ((pins->button_port == NULL) || (pins->button_pin == 0u)) {
        return PM_ERR_DISABLED;
    }

    *pressed = (HAL_GPIO_ReadPin(pins->button_port, pins->button_pin) ==
                GPIO_PIN_RESET);
    return PM_OK;
}

/* PA8/PA9 share EXTI9_5. Both edges of both pins call the core hook. */
void pm_f1_exti9_5_irq(void)
{
    uint8_t i;

    for (i = 0u; i < PM_F1_ENCODER_COUNT; i++) {
        pm_f1_encoder_t            *s = &s_encoder[i];
        const pm_f1_encoder_pins_t *pins;

        if ((s->opened == 0u) || (s->owner == NULL)) {
            continue;
        }
        pins = &pm_f1_encoder_ctx.pins[i];
        if ((EXTI->PR & (uint32_t)(pins->a_pin | pins->b_pin)) == 0u) {
            continue;
        }
        EXTI->PR = (uint32_t)(pins->a_pin | pins->b_pin);   /* write 1 to clear */
        pm_encoder_hw_edge(s->owner, encoder_read_ab(pins));
    }
}

const pm_encoder_ops_t pm_f1_encoder_ops = {
    .open        = f1_encoder_open,
    .close       = f1_encoder_close,
    .read_button = f1_encoder_read_button,
};

#endif /* PM_ENABLE_ENCODER */
