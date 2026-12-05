#include "pm_port_stm32f1.h"
#include "pm_f1_interrupts.h"
#include "pm_config.h"
#include "pm_osal.h"
#ifndef PM_F1_BOARD_HEADER
#define PM_F1_BOARD_HEADER "board_f103c8.h"
#endif
#include PM_F1_BOARD_HEADER
#include "pm_uart.h"
#include <string.h>

/* ------------------------------------------------------------------ UART */

PM_STATIC_ASSERT(BOARD_UART_COUNT == PM_F1_UART_COUNT,
                 board_uart_count_must_match_port);

typedef struct {
    USART_TypeDef       *inst;
    IRQn_Type            irqn;
    UART_HandleTypeDef   huart;
    pm_uart_t           *owner;
    uint8_t              rx_byte;
    uint8_t              opened;
} pm_f1_uart_t;

static pm_f1_uart_t s_uart[PM_F1_UART_COUNT] = {
    { .inst = USART1, .irqn = USART1_IRQn },
    { .inst = USART2, .irqn = USART2_IRQn },
    { .inst = USART3, .irqn = USART3_IRQn },
};

static pm_f1_uart_t *uart_from_handle(UART_HandleTypeDef *huart)
{
    uint8_t i;

    for (i = 0u; i < PM_F1_UART_COUNT; i++) {
        if (&s_uart[i].huart == huart) {
            return &s_uart[i];
        }
    }
    return NULL;
}

static void uart_gpio_init(const pm_f1_uart_ctx_t *ctx, uint8_t idx)
{
    const pm_f1_uart_pins_t *pins = &ctx->pins[idx];
    GPIO_InitTypeDef init;

    pm_f1_gpio_clock_enable(pins->tx_port);
    pm_f1_gpio_clock_enable(pins->rx_port);

    /* TX: alternate-function push-pull. */
    init.Speed = GPIO_SPEED_FREQ_HIGH;
    init.Pull  = GPIO_NOPULL;
    init.Pin   = pins->tx_pin;
    init.Mode  = GPIO_MODE_AF_PP;
    HAL_GPIO_Init(pins->tx_port, &init);

    /* RX: plain input with pull-up. On STM32F1 an AF_PP RX pin keeps the
     * output driver active, which blocks the peer's TX line. */
    init.Pull  = GPIO_PULLUP;
    init.Pin   = pins->rx_pin;
    init.Mode  = GPIO_MODE_INPUT;
    HAL_GPIO_Init(pins->rx_port, &init);
}

static void uart_clk_enable(uint8_t idx)
{
    if (idx == 0u) {
        __HAL_RCC_USART1_CLK_ENABLE();
    } else if (idx == 1u) {
        __HAL_RCC_USART2_CLK_ENABLE();
    } else {
        __HAL_RCC_USART3_CLK_ENABLE();
    }
}

static uint32_t uart_parity_to_hal(pm_uart_parity_t parity)
{
    switch (parity) {
    case PM_UART_PARITY_EVEN: return UART_PARITY_EVEN;
    case PM_UART_PARITY_ODD:  return UART_PARITY_ODD;
    case PM_UART_PARITY_NONE:
    default:                  return UART_PARITY_NONE;
    }
}

static pm_err_t f1_uart_open(void *ctx, pm_uart_t *u, const pm_uart_cfg_t *cfg)
{
    pm_f1_uart_t *h;
    uint8_t idx;

    const pm_f1_uart_ctx_t *c = (const pm_f1_uart_ctx_t *)ctx;

    if ((u == NULL) || (cfg == NULL) || (c == NULL)) {
        return PM_ERR_NULL;
    }
    idx = cfg->hw_id;
    if ((idx >= PM_F1_UART_COUNT) || (idx >= c->count)) {
        return PM_ERR_RANGE;
    }
    h = &s_uart[idx];
    if (h->opened != 0u) {
        return PM_ERR_BUSY;
    }

    uart_clk_enable(idx);
    uart_gpio_init(c, idx);

    h->huart.Instance          = h->inst;
    h->huart.Init.BaudRate     = cfg->baudrate;
    h->huart.Init.WordLength   = UART_WORDLENGTH_8B;
    h->huart.Init.StopBits     = (cfg->stop_bits == PM_UART_STOP_2) ? UART_STOPBITS_2
                                                                    : UART_STOPBITS_1;
    h->huart.Init.Parity       = uart_parity_to_hal(cfg->parity);
    h->huart.Init.Mode         = UART_MODE_TX_RX;
    h->huart.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    h->huart.Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(&h->huart) != HAL_OK) {
        return PM_ERR_IO;
    }

    HAL_NVIC_SetPriority(h->irqn, PM_F1_UART_IRQ_PRIORITY, 0u);
    HAL_NVIC_EnableIRQ(h->irqn);

    h->owner  = u;
    h->opened = 1u;
    return PM_OK;
}

static void f1_uart_close(void *ctx, pm_uart_t *u)
{
    pm_f1_uart_t *h;
    uint8_t idx;

    PM_UNUSED(ctx);

    if (u == NULL) {
        return;
    }
    idx = u->hw_id;
    if (idx >= PM_F1_UART_COUNT) {
        return;
    }
    h = &s_uart[idx];

    HAL_NVIC_DisableIRQ(h->irqn);
    (void)HAL_UART_DeInit(&h->huart);
    h->owner  = NULL;
    h->opened = 0u;
}

static pm_err_t f1_uart_start_tx(void *ctx, pm_uart_t *u, const uint8_t *data, uint16_t len)
{
    pm_f1_uart_t *h;

    PM_UNUSED(ctx);

    if ((u == NULL) || (data == NULL) || (len == 0u)) {
        return PM_ERR_PARAM;
    }
    h = &s_uart[u->hw_id];
    return (HAL_UART_Transmit_IT(&h->huart, (uint8_t *)(uintptr_t)data, len) == HAL_OK)
               ? PM_OK
               : PM_ERR_BUSY;
}

static void f1_uart_enable_rx(void *ctx, pm_uart_t *u)
{
    pm_f1_uart_t *h;

    PM_UNUSED(ctx);

    if (u == NULL) {
        return;
    }
    h = &s_uart[u->hw_id];
    (void)HAL_UART_Receive_IT(&h->huart, &h->rx_byte, 1u);
}

static void f1_uart_disable_rx(void *ctx, pm_uart_t *u)
{
    pm_f1_uart_t *h;

    PM_UNUSED(ctx);

    if (u == NULL) {
        return;
    }
    h = &s_uart[u->hw_id];
    __HAL_UART_DISABLE_IT(&h->huart, UART_IT_RXNE);
}

const pm_uart_ops_t pm_f1_uart_ops = {
    .open       = f1_uart_open,
    .close      = f1_uart_close,
    .start_tx   = f1_uart_start_tx,
    .enable_rx  = f1_uart_enable_rx,
    .disable_rx = f1_uart_disable_rx,
};

/* ------------------------------------------------------------- HAL events */

void pm_f1_uart_rx_complete(UART_HandleTypeDef *huart)
{
    pm_f1_uart_t *h = uart_from_handle(huart);

    if (h == NULL) {
        return;
    }
    if (h->owner != NULL) {
        pm_uart_hw_rx_byte(h->owner, h->rx_byte);
    }
    (void)HAL_UART_Receive_IT(huart, &h->rx_byte, 1u);
}

void pm_f1_uart_tx_complete(UART_HandleTypeDef *huart)
{
    pm_f1_uart_t *h = uart_from_handle(huart);

    if ((h != NULL) && (h->owner != NULL)) {
        pm_uart_hw_tx_complete(h->owner);
    }
}

void pm_f1_uart_error(UART_HandleTypeDef *huart)
{
    pm_f1_uart_t *h = uart_from_handle(huart);

    if (h == NULL) {
        return;
    }
    if (h->owner != NULL) {
        pm_uart_hw_error(h->owner, (uint16_t)huart->ErrorCode);
    }
    huart->ErrorCode = HAL_UART_ERROR_NONE;
    (void)HAL_UART_Receive_IT(huart, &h->rx_byte, 1u);
}

void pm_f1_usart1_irq(void)
{
    HAL_UART_IRQHandler(&s_uart[0].huart);
}

void pm_f1_usart2_irq(void)
{
    HAL_UART_IRQHandler(&s_uart[1].huart);
}

void pm_f1_usart3_irq(void)
{
    HAL_UART_IRQHandler(&s_uart[2].huart);
}
