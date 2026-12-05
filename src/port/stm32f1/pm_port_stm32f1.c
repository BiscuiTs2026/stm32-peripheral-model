/* STM32F1 registry, GPIO and forwarding entry points. */
#include "pm_port_stm32f1.h"
#include "pm_f1_interrupts.h"
#include "pm_timer.h"

#ifndef PM_F1_BOARD_HEADER
#define PM_F1_BOARD_HEADER "board_f103c8.h"
#endif
#include PM_F1_BOARD_HEADER

/* ------------------------------------------------------------------ GPIO */

void pm_f1_gpio_clock_enable(GPIO_TypeDef *port)
{
    if (port == GPIOA) {
        __HAL_RCC_GPIOA_CLK_ENABLE();
    } else if (port == GPIOB) {
        __HAL_RCC_GPIOB_CLK_ENABLE();
    } else if (port == GPIOC) {
        __HAL_RCC_GPIOC_CLK_ENABLE();
    } else if (port == GPIOD) {
        __HAL_RCC_GPIOD_CLK_ENABLE();
    }
}

static uint32_t gpio_speed_to_hal(pm_gpio_speed_t speed)
{
    switch (speed) {
    case PM_GPIO_SPEED_LOW:    return GPIO_SPEED_FREQ_LOW;
    case PM_GPIO_SPEED_MEDIUM: return GPIO_SPEED_FREQ_MEDIUM;
    case PM_GPIO_SPEED_HIGH:   return GPIO_SPEED_FREQ_HIGH;
    default:                   return GPIO_SPEED_FREQ_LOW;
    }
}

static uint32_t gpio_pull_to_hal(pm_gpio_pull_t pull)
{
    switch (pull) {
    case PM_GPIO_PULL_UP:   return GPIO_PULLUP;
    case PM_GPIO_PULL_DOWN: return GPIO_PULLDOWN;
    case PM_GPIO_PULL_NONE:
    default:                return GPIO_NOPULL;
    }
}

static pm_err_t f1_gpio_configure(void *ctx, pm_gpio_pin_t pin, const pm_gpio_cfg_t *cfg)
{
    const pm_f1_gpio_ctx_t *c = (const pm_f1_gpio_ctx_t *)ctx;
    const pm_f1_gpio_map_t *m;
    GPIO_InitTypeDef init;

    if ((c == NULL) || (cfg == NULL)) {
        return PM_ERR_NULL;
    }
    if (pin.id >= c->count) {
        return PM_ERR_RANGE;
    }

    m = &c->map[pin.id];
    if ((m->port == NULL) || (m->pin == 0u)) {
        return PM_ERR_PARAM;
    }

    pm_f1_gpio_clock_enable(m->port);

    init.Pin   = m->pin;
    init.Speed = gpio_speed_to_hal(cfg->speed);
    init.Pull  = gpio_pull_to_hal(cfg->pull);
    if (cfg->dir == PM_GPIO_DIR_OUT) {
        init.Mode = GPIO_MODE_OUTPUT_PP;
    } else {
        init.Mode = (cfg->pull == PM_GPIO_PULL_NONE) ? GPIO_MODE_INPUT
                                                     : GPIO_MODE_INPUT;
    }

    HAL_GPIO_Init(m->port, &init);

    if (cfg->dir == PM_GPIO_DIR_OUT) {
        HAL_GPIO_WritePin(m->port, m->pin,
                          (cfg->initial_level == PM_GPIO_LEVEL_HIGH) ? GPIO_PIN_SET
                                                                     : GPIO_PIN_RESET);
    }
    return PM_OK;
}

static pm_err_t f1_gpio_write(void *ctx, pm_gpio_pin_t pin, pm_gpio_level_t level)
{
    const pm_f1_gpio_ctx_t *c = (const pm_f1_gpio_ctx_t *)ctx;
    const pm_f1_gpio_map_t *m;

    if (c == NULL) {
        return PM_ERR_NULL;
    }
    if (pin.id >= c->count) {
        return PM_ERR_RANGE;
    }
    m = &c->map[pin.id];
    HAL_GPIO_WritePin(m->port, m->pin,
                      (level == PM_GPIO_LEVEL_HIGH) ? GPIO_PIN_SET : GPIO_PIN_RESET);
    return PM_OK;
}

static pm_err_t f1_gpio_read(void *ctx, pm_gpio_pin_t pin, pm_gpio_level_t *level)
{
    const pm_f1_gpio_ctx_t *c = (const pm_f1_gpio_ctx_t *)ctx;
    const pm_f1_gpio_map_t *m;

    if ((c == NULL) || (level == NULL)) {
        return PM_ERR_NULL;
    }
    if (pin.id >= c->count) {
        return PM_ERR_RANGE;
    }
    m = &c->map[pin.id];
    *level = (HAL_GPIO_ReadPin(m->port, m->pin) == GPIO_PIN_SET) ? PM_GPIO_LEVEL_HIGH
                                                                 : PM_GPIO_LEVEL_LOW;
    return PM_OK;
}

static const pm_gpio_ops_t s_gpio_ops = {
    .configure = f1_gpio_configure,
    .write     = f1_gpio_write,
    .read      = f1_gpio_read,
};

/* ---------------------------------------------------------- port registry */

static const pm_port_t s_port = {
    .gpio           = &s_gpio_ops,
    .gpio_ctx       = (void *)&pm_f1_gpio_ctx,
    .gpio_pin_count = (uint16_t)BOARD_GPIO_COUNT,
    .uart           = &pm_f1_uart_ops,
    .uart_ctx       = (void *)&pm_f1_uart_ctx,
    .uart_count     = (uint8_t)PM_F1_UART_COUNT,
#if defined(PM_ENABLE_SPI)
    .spi            = &pm_f1_spi_ops,
    .spi_ctx        = (void *)&pm_f1_spi_ctx,
    .spi_count      = (uint8_t)PM_F1_SPI_COUNT,
#endif
#if defined(PM_ENABLE_I2C)
    .i2c            = &pm_f1_i2c_ops,
    .i2c_ctx        = (void *)&pm_f1_i2c_ctx,
    .i2c_count      = (uint8_t)PM_F1_I2C_COUNT,
#endif
#if defined(PM_ENABLE_ADC)
    .adc            = &pm_f1_adc_ops,
    .adc_ctx        = (void *)&pm_f1_adc_ctx,
    .adc_count      = (uint8_t)PM_F1_ADC_COUNT,
#endif
#if defined(PM_ENABLE_ADC_SCAN)
    .adc_scan       = &pm_f1_adc_scan_ops,
    .adc_scan_ctx   = (void *)&pm_f1_adc_ctx,
    .adc_scan_count = (uint8_t)PM_F1_ADC_COUNT,
#endif
#if defined(PM_ENABLE_PWM)
    .pwm            = &pm_f1_pwm_ops,
    .pwm_ctx        = (void *)&pm_f1_pwm_ctx,
    .pwm_count      = (uint8_t)PM_F1_PWM_COUNT,
#endif
#if defined(PM_ENABLE_TONE)
    .tone           = &pm_f1_tone_ops,
    .tone_ctx       = (void *)&pm_f1_tone_ctx,
    .tone_count     = (uint8_t)PM_F1_TONE_COUNT,
#endif
#if defined(PM_ENABLE_TRACK)
    .track          = &pm_f1_track_ops,
    .track_ctx      = (void *)&pm_f1_track_ctx,
    .track_count    = (uint8_t)PM_F1_TRACK_COUNT,
#endif
#if defined(PM_ENABLE_ENCODER)
    .encoder        = &pm_f1_encoder_ops,
    .encoder_ctx    = (void *)&pm_f1_encoder_ctx,
    .encoder_count  = (uint8_t)PM_F1_ENCODER_COUNT,
#endif
#if defined(PM_ENABLE_RTC)
    .rtc            = &pm_f1_rtc_ops,
    .rtc_ctx       = NULL,
    .rtc_count     = (uint8_t)PM_F1_RTC_COUNT,
#endif
#if defined(PM_ENABLE_BKP)
    .bkp            = &pm_f1_bkp_ops,
    .bkp_ctx       = NULL,
    .bkp_count     = (uint8_t)PM_F1_BKP_COUNT,
#endif
};

const pm_port_t *pm_port_get(void)
{
#if defined(PM_ENABLE_PWM) || defined(PM_ENABLE_TONE)
    /* Lets pm_timer_claim() see timers started outside the model. Idempotent;
     * pm_port_stm32f1.c is the only port in this repository. */
    pm_timer_set_probe(pm_f1_timer_externally_busy, NULL);
#endif
    return &s_port;
}

/* Default entry points for bare-metal projects. */
#ifndef PM_F1_DEFAULT_IRQ_HANDLERS
#define PM_F1_DEFAULT_IRQ_HANDLERS 1
#endif
#ifndef PM_F1_DEFAULT_HAL_CALLBACKS
#define PM_F1_DEFAULT_HAL_CALLBACKS 1
#endif
#if PM_F1_DEFAULT_IRQ_HANDLERS
#define PM_F1_IRQ_FORWARD(vector, dispatch) \
    void vector(void) { dispatch(); }
#else
#define PM_F1_IRQ_FORWARD(vector, dispatch)
#endif
#if PM_F1_DEFAULT_HAL_CALLBACKS
#define PM_F1_HAL_FORWARD(callback, dispatch, type) \
    void callback(type *handle) { dispatch(handle); }
#else
#define PM_F1_HAL_FORWARD(callback, dispatch, type)
#endif

PM_F1_IRQ_FORWARD(USART1_IRQHandler, pm_f1_usart1_irq)
PM_F1_IRQ_FORWARD(USART2_IRQHandler, pm_f1_usart2_irq)
PM_F1_IRQ_FORWARD(USART3_IRQHandler, pm_f1_usart3_irq)
PM_F1_HAL_FORWARD(HAL_UART_RxCpltCallback, pm_f1_uart_rx_complete, UART_HandleTypeDef)
PM_F1_HAL_FORWARD(HAL_UART_TxCpltCallback, pm_f1_uart_tx_complete, UART_HandleTypeDef)
PM_F1_HAL_FORWARD(HAL_UART_ErrorCallback, pm_f1_uart_error, UART_HandleTypeDef)

#if defined(PM_ENABLE_SPI)
PM_F1_IRQ_FORWARD(SPI1_IRQHandler, pm_f1_spi1_irq)
PM_F1_IRQ_FORWARD(SPI2_IRQHandler, pm_f1_spi2_irq)
PM_F1_IRQ_FORWARD(DMA1_Channel2_IRQHandler, pm_f1_dma1_channel2_irq)
PM_F1_IRQ_FORWARD(DMA1_Channel3_IRQHandler, pm_f1_dma1_channel3_irq)
PM_F1_IRQ_FORWARD(DMA1_Channel4_IRQHandler, pm_f1_dma1_channel4_irq)
PM_F1_IRQ_FORWARD(DMA1_Channel5_IRQHandler, pm_f1_dma1_channel5_irq)
PM_F1_HAL_FORWARD(HAL_SPI_TxRxCpltCallback, pm_f1_spi_tx_rx_complete, SPI_HandleTypeDef)
PM_F1_HAL_FORWARD(HAL_SPI_ErrorCallback, pm_f1_spi_error, SPI_HandleTypeDef)
#endif

#if defined(PM_ENABLE_I2C)
PM_F1_IRQ_FORWARD(I2C1_EV_IRQHandler, pm_f1_i2c1_ev_irq)
PM_F1_IRQ_FORWARD(I2C1_ER_IRQHandler, pm_f1_i2c1_er_irq)
PM_F1_HAL_FORWARD(HAL_I2C_MasterTxCpltCallback, pm_f1_i2c_master_tx_complete, I2C_HandleTypeDef)
PM_F1_HAL_FORWARD(HAL_I2C_MasterRxCpltCallback, pm_f1_i2c_master_rx_complete, I2C_HandleTypeDef)
PM_F1_HAL_FORWARD(HAL_I2C_ErrorCallback, pm_f1_i2c_error, I2C_HandleTypeDef)
#endif

#if defined(PM_ENABLE_ADC)
PM_F1_IRQ_FORWARD(ADC1_2_IRQHandler, pm_f1_adc1_2_irq)
#endif
#if defined(PM_ENABLE_ADC_SCAN)
PM_F1_IRQ_FORWARD(DMA1_Channel1_IRQHandler, pm_f1_dma1_channel1_irq)
#endif
#if defined(PM_ENABLE_ADC) || defined(PM_ENABLE_ADC_SCAN)
PM_F1_HAL_FORWARD(HAL_ADC_ConvCpltCallback, pm_f1_adc_conversion_complete, ADC_HandleTypeDef)
PM_F1_HAL_FORWARD(HAL_ADC_ErrorCallback, pm_f1_adc_error, ADC_HandleTypeDef)
#endif

#if defined(PM_ENABLE_TONE)
PM_F1_IRQ_FORWARD(TIM2_IRQHandler, pm_f1_tim2_irq)
PM_F1_IRQ_FORWARD(TIM3_IRQHandler, pm_f1_tim3_irq)
PM_F1_IRQ_FORWARD(TIM4_IRQHandler, pm_f1_tim4_irq)
PM_F1_HAL_FORWARD(HAL_TIM_PeriodElapsedCallback, pm_f1_tim_period_elapsed, TIM_HandleTypeDef)
#endif

#if defined(PM_ENABLE_ENCODER)
PM_F1_IRQ_FORWARD(EXTI9_5_IRQHandler, pm_f1_exti9_5_irq)
#endif
