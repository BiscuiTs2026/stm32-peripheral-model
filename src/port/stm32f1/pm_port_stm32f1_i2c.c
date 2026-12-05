#include "pm_port_stm32f1.h"
#include "pm_f1_interrupts.h"
#include "pm_config.h"
#include "pm_i2c.h"
#include <string.h>

#if defined(PM_ENABLE_I2C)
/* ------------------------------------------------------------------- I2C */

#define PM_F1_I2C_RECOVERY_PULSES 9u
#define PM_F1_I2C_RECOVERY_SCL_MS 2u

/* Backend-local error bit used when the read phase of a write_read cannot be
 * started from the TX-complete callback. It is not a HAL error code. */
#define PM_F1_I2C_LOCAL_ERR 0x8000u

typedef struct {
    I2C_TypeDef       *inst;
    IRQn_Type          ev_irqn;
    IRQn_Type          er_irqn;
    I2C_HandleTypeDef  hi2c;
    pm_i2c_t          *owner;
    const uint8_t     *wr_buf;
    uint8_t           *rd_buf;
    uint16_t           wr_len;
    uint16_t           rd_len;
    uint8_t            addr8;      /* device address shifted left by one */
    uint8_t            opened;
    uint8_t            phase;      /* 0 = write, 1 = read */
} pm_f1_i2c_t;

static pm_f1_i2c_t s_i2c[PM_F1_I2C_COUNT] = {
    { .inst = I2C1, .ev_irqn = I2C1_EV_IRQn, .er_irqn = I2C1_ER_IRQn },
};

static pm_f1_i2c_t *i2c_from_handle(I2C_HandleTypeDef *hi2c)
{
    uint8_t i;

    for (i = 0u; i < PM_F1_I2C_COUNT; i++) {
        if (&s_i2c[i].hi2c == hi2c) {
            return &s_i2c[i];
        }
    }
    return NULL;
}

static void i2c_clk_enable(uint8_t idx)
{
    if (idx == 0u) {
        __HAL_RCC_I2C1_CLK_ENABLE();
    } else {
        __HAL_RCC_I2C2_CLK_ENABLE();
    }
}

static void i2c_gpio_init(const pm_f1_i2c_pins_t *pins, uint32_t mode)
{
    GPIO_InitTypeDef init;

    pm_f1_gpio_clock_enable(pins->scl_port);
    pm_f1_gpio_clock_enable(pins->sda_port);

    /* Release both lines before switching them to open-drain outputs. */
    HAL_GPIO_WritePin(pins->scl_port, pins->scl_pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(pins->sda_port, pins->sda_pin, GPIO_PIN_SET);
    init.Mode  = mode;
    init.Pull  = GPIO_NOPULL;  /* Open-drain outputs use the board's pull-ups. */
    init.Speed = GPIO_SPEED_FREQ_HIGH;

    init.Pin = pins->scl_pin;
    HAL_GPIO_Init(pins->scl_port, &init);
    init.Pin = pins->sda_pin;
    HAL_GPIO_Init(pins->sda_port, &init);
}

static void i2c_enable_irqs(const pm_f1_i2c_t *h)
{
    HAL_NVIC_ClearPendingIRQ(h->ev_irqn);
    HAL_NVIC_ClearPendingIRQ(h->er_irqn);
    HAL_NVIC_EnableIRQ(h->ev_irqn);
    HAL_NVIC_EnableIRQ(h->er_irqn);
}

/* Bytes moved in the current transaction, read before the peripheral is
 * reset. During the read phase the write phase is already complete. */
static uint16_t i2c_progress(const pm_f1_i2c_t *h)
{
    uint16_t cur = 0u;

    if (h->hi2c.XferSize > h->hi2c.XferCount) {
        cur = (uint16_t)(h->hi2c.XferSize - h->hi2c.XferCount);
    }
    if (h->phase == 0u) {
        return cur;
    }
    return (uint16_t)(h->wr_len + cur);
}

/* SCL as actually programmed in CCR, not as requested. Standard mode:
 * SCL = PCLK1 / (2 * CCR); fast mode with DUTY_2: PCLK1 / (3 * CCR). */
static uint32_t i2c_actual_hz(const pm_f1_i2c_t *h)
{
    uint32_t ccr = (uint32_t)(h->inst->CCR & I2C_CCR_CCR);
    uint32_t pclk = HAL_RCC_GetPCLK1Freq();

    if (ccr == 0u) {
        return 0u;
    }
    if (h->hi2c.Init.ClockSpeed > 100000u) {
        return pclk / (3u * ccr);
    }
    return pclk / (2u * ccr);
}

static pm_err_t f1_i2c_open(void *ctx, pm_i2c_t *i, const pm_i2c_cfg_t *cfg,
                            uint32_t *actual_hz)
{
    const pm_f1_i2c_ctx_t *c = (const pm_f1_i2c_ctx_t *)ctx;
    const pm_f1_i2c_pins_t *pins;
    pm_f1_i2c_t *h;

    if ((c == NULL) || (i == NULL) || (cfg == NULL) || (actual_hz == NULL)) {
        return PM_ERR_NULL;
    }
    if ((cfg->hw_id >= PM_F1_I2C_COUNT) || (cfg->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }

    h = &s_i2c[cfg->hw_id];
    if (h->opened != 0u) {
        return PM_ERR_BUSY;
    }

    pins = &c->pins[cfg->hw_id];
    if ((pins->scl_port == NULL) || (pins->sda_port == NULL)) {
        return PM_ERR_PARAM;
    }

    i2c_clk_enable(cfg->hw_id);
    i2c_gpio_init(pins, GPIO_MODE_AF_OD);

    h->hi2c.Instance             = h->inst;
    h->hi2c.Init.ClockSpeed      = cfg->clock_hz;
    h->hi2c.Init.DutyCycle       = I2C_DUTYCYCLE_2;
    h->hi2c.Init.OwnAddress1     = 0u;      /* master only */
    h->hi2c.Init.AddressingMode  = I2C_ADDRESSINGMODE_7BIT;
    h->hi2c.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    h->hi2c.Init.OwnAddress2     = 0u;
    h->hi2c.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    h->hi2c.Init.NoStretchMode   = I2C_NOSTRETCH_DISABLE;

    if (HAL_I2C_Init(&h->hi2c) != HAL_OK) {
        (void)HAL_I2C_DeInit(&h->hi2c);
        return PM_ERR_IO;
    }

    /* EV and ER share the HAL handle and the model's event queue. */
    HAL_NVIC_SetPriority(h->ev_irqn, PM_F1_I2C_IRQ_PRIORITY, 0u);
    HAL_NVIC_SetPriority(h->er_irqn, PM_F1_I2C_IRQ_PRIORITY, 0u);
    h->owner  = i;
    h->opened = 1u;
    h->phase  = 0u;
    i2c_enable_irqs(h);
    *actual_hz = i2c_actual_hz(h);
    if (*actual_hz == 0u) {
        *actual_hz = cfg->clock_hz;
    }
    return PM_OK;
}

static void f1_i2c_close(void *ctx, pm_i2c_t *i)
{
    PM_UNUSED(ctx);

    if ((i == NULL) || (i->hw_id >= PM_F1_I2C_COUNT)) {
        return;
    }

    {
        pm_f1_i2c_t *h = &s_i2c[i->hw_id];

        HAL_NVIC_DisableIRQ(h->ev_irqn);
        HAL_NVIC_DisableIRQ(h->er_irqn);
        (void)HAL_I2C_DeInit(&h->hi2c);

        h->owner  = NULL;
        h->opened = 0u;
        h->phase  = 0u;
        h->wr_buf = NULL;
        h->rd_buf = NULL;
        h->wr_len = 0u;
        h->rd_len = 0u;
    }
}

static pm_err_t i2c_start_result(HAL_StatusTypeDef st)
{
    if (st == HAL_OK) {
        return PM_OK;
    }
    return (st == HAL_BUSY) ? PM_ERR_BUSY : PM_ERR_IO;
}

static pm_err_t f1_i2c_start_write(void *ctx, pm_i2c_t *i, uint8_t addr7,
                                   const uint8_t *data, uint16_t len)
{
    pm_f1_i2c_t *h;

    PM_UNUSED(ctx);

    if ((i == NULL) || (data == NULL)) {
        return PM_ERR_NULL;
    }
    if (i->hw_id >= PM_F1_I2C_COUNT) {
        return PM_ERR_RANGE;
    }
    h = &s_i2c[i->hw_id];

    h->addr8  = (uint8_t)(addr7 << 1);
    h->wr_buf = data;
    h->rd_buf = NULL;
    h->wr_len = len;
    h->rd_len = 0u;
    h->phase  = 0u;

    return i2c_start_result(HAL_I2C_Master_Transmit_IT(
        &h->hi2c, h->addr8, (uint8_t *)(uintptr_t)data, len));
}

static pm_err_t f1_i2c_start_read(void *ctx, pm_i2c_t *i, uint8_t addr7,
                                  uint8_t *data, uint16_t len)
{
    pm_f1_i2c_t *h;

    PM_UNUSED(ctx);

    if ((i == NULL) || (data == NULL)) {
        return PM_ERR_NULL;
    }
    if (i->hw_id >= PM_F1_I2C_COUNT) {
        return PM_ERR_RANGE;
    }
    h = &s_i2c[i->hw_id];

    h->addr8  = (uint8_t)(addr7 << 1);
    h->wr_buf = NULL;
    h->rd_buf = data;
    h->wr_len = 0u;
    h->rd_len = len;
    h->phase  = 1u;

    return i2c_start_result(
        HAL_I2C_Master_Receive_IT(&h->hi2c, h->addr8, data, len));
}

static pm_err_t f1_i2c_start_write_read(void *ctx, pm_i2c_t *i, uint8_t addr7,
                                        const uint8_t *wr, uint16_t wr_len,
                                        uint8_t *rd, uint16_t rd_len)
{
    pm_f1_i2c_t *h;

    PM_UNUSED(ctx);

    if ((i == NULL) || (wr == NULL) || (rd == NULL)) {
        return PM_ERR_NULL;
    }
    if (i->hw_id >= PM_F1_I2C_COUNT) {
        return PM_ERR_RANGE;
    }
    h = &s_i2c[i->hw_id];

    h->addr8  = (uint8_t)(addr7 << 1);
    h->wr_buf = wr;
    h->rd_buf = rd;
    h->wr_len = wr_len;
    h->rd_len = rd_len;
    h->phase  = 0u;

    /* No STOP after the write: the read phase continues with a repeated
     * START from the TX-complete callback. */
    return i2c_start_result(HAL_I2C_Master_Seq_Transmit_IT(
        &h->hi2c, h->addr8, (uint8_t *)(uintptr_t)wr, wr_len,
        I2C_FIRST_FRAME));
}

/* Resets the peripheral instead of issuing an asynchronous abort: HAL's
 * abort path itself waits for the bus, and the model needs a bounded return.
 * The price is that a slave holding SDA low is not cleared here. */
static pm_err_t f1_i2c_abort(void *ctx, pm_i2c_t *i, uint16_t *done)
{
    pm_f1_i2c_t *h;
    HAL_StatusTypeDef rc;

    PM_UNUSED(ctx);

    if ((i == NULL) || (done == NULL)) {
        return PM_ERR_NULL;
    }
    if (i->hw_id >= PM_F1_I2C_COUNT) {
        return PM_ERR_RANGE;
    }
    h = &s_i2c[i->hw_id];

    HAL_NVIC_DisableIRQ(h->ev_irqn);
    HAL_NVIC_DisableIRQ(h->er_irqn);
    if (i->active == 0u) {
        /* The terminal ISR finished before both vectors were masked. */
        HAL_NVIC_EnableIRQ(h->ev_irqn);
        HAL_NVIC_EnableIRQ(h->er_irqn);
        return PM_OK;
    }
    *done = i2c_progress(h);
    (void)HAL_I2C_DeInit(&h->hi2c);
    rc = HAL_I2C_Init(&h->hi2c);

    h->phase  = 0u;
    h->wr_buf = NULL;
    h->rd_buf = NULL;
    h->wr_len = 0u;
    h->rd_len = 0u;

    i2c_enable_irqs(h);
    return (rc == HAL_OK) ? PM_OK : PM_ERR_IO;
}

static bool i2c_release_scl(const pm_f1_i2c_pins_t *pins)
{
    const uint32_t start = HAL_GetTick();

    HAL_GPIO_WritePin(pins->scl_port, pins->scl_pin, GPIO_PIN_SET);
    while (HAL_GPIO_ReadPin(pins->scl_port, pins->scl_pin) == GPIO_PIN_RESET) {
        if ((uint32_t)(HAL_GetTick() - start) >= PM_F1_I2C_RECOVERY_SCL_MS) {
            return false;
        }
    }
    return true;
}

static pm_err_t i2c_clear_lines(const pm_f1_i2c_pins_t *pins)
{
    uint8_t pulse;

    if (!i2c_release_scl(pins)) {
        return PM_ERR_BUS;
    }
    if (HAL_GPIO_ReadPin(pins->sda_port, pins->sda_pin) == GPIO_PIN_SET) {
        return PM_OK;
    }

    for (pulse = 0u; pulse < PM_F1_I2C_RECOVERY_PULSES; pulse++) {
        HAL_GPIO_WritePin(pins->scl_port, pins->scl_pin, GPIO_PIN_RESET);
        HAL_Delay(1u);
        if (!i2c_release_scl(pins)) {
            return PM_ERR_BUS;
        }
        HAL_Delay(1u);
        if (HAL_GPIO_ReadPin(pins->sda_port, pins->sda_pin) == GPIO_PIN_SET) {
            break;
        }
    }
    if (HAL_GPIO_ReadPin(pins->sda_port, pins->sda_pin) == GPIO_PIN_RESET) {
        return PM_ERR_BUS;
    }

    /* STOP: hold SDA low, release SCL, then release SDA. */
    HAL_GPIO_WritePin(pins->scl_port, pins->scl_pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(pins->sda_port, pins->sda_pin, GPIO_PIN_RESET);
    HAL_Delay(1u);
    if (!i2c_release_scl(pins)) {
        return PM_ERR_BUS;
    }
    HAL_Delay(1u);
    HAL_GPIO_WritePin(pins->sda_port, pins->sda_pin, GPIO_PIN_SET);
    HAL_Delay(1u);
    return (HAL_GPIO_ReadPin(pins->sda_port, pins->sda_pin) == GPIO_PIN_SET) ?
           PM_OK : PM_ERR_BUS;
}

static pm_err_t f1_i2c_recover_bus(void *ctx, pm_i2c_t *i)
{
    const pm_f1_i2c_ctx_t *c = (const pm_f1_i2c_ctx_t *)ctx;
    const pm_f1_i2c_pins_t *pins = &c->pins[i->hw_id];
    pm_f1_i2c_t *h = &s_i2c[i->hw_id];
    pm_err_t rc;

    HAL_NVIC_DisableIRQ(h->ev_irqn);
    HAL_NVIC_DisableIRQ(h->er_irqn);
    (void)HAL_I2C_DeInit(&h->hi2c);
    i2c_gpio_init(pins, GPIO_MODE_OUTPUT_OD);
    rc = i2c_clear_lines(pins);
    i2c_gpio_init(pins, GPIO_MODE_AF_OD);
    if (HAL_I2C_Init(&h->hi2c) != HAL_OK) {
        rc = PM_ERR_IO;
    }
    i2c_enable_irqs(h);
    return rc;
}

const pm_i2c_ops_t pm_f1_i2c_ops = {
    .open            = f1_i2c_open,
    .close           = f1_i2c_close,
    .start_write     = f1_i2c_start_write,
    .start_read      = f1_i2c_start_read,
    .start_write_read = f1_i2c_start_write_read,
    .abort           = f1_i2c_abort,
    .recover_bus     = f1_i2c_recover_bus,
};

void pm_f1_i2c_master_tx_complete(I2C_HandleTypeDef *hi2c)
{
    pm_f1_i2c_t *h = i2c_from_handle(hi2c);

    if ((h == NULL) || (h->owner == NULL)) {
        return;
    }

    if ((h->rd_len != 0u) && (h->rd_buf != NULL) && (h->phase == 0u)) {
        /* write_read: repeated START, then read until STOP. */
        if (HAL_I2C_Master_Seq_Receive_IT(hi2c, h->addr8, h->rd_buf,
                                          h->rd_len,
                                          I2C_LAST_FRAME) == HAL_OK) {
            h->phase = 1u;
            return;
        }
        pm_i2c_hw_error(h->owner, PM_F1_I2C_LOCAL_ERR, h->wr_len);
        return;
    }

    pm_i2c_hw_done(h->owner, h->wr_len, 0u);
}

void pm_f1_i2c_master_rx_complete(I2C_HandleTypeDef *hi2c)
{
    pm_f1_i2c_t *h = i2c_from_handle(hi2c);

    if ((h != NULL) && (h->owner != NULL)) {
        pm_i2c_hw_done(h->owner, h->wr_len, h->rd_len);
    }
}

void pm_f1_i2c_error(I2C_HandleTypeDef *hi2c)
{
    pm_f1_i2c_t *h = i2c_from_handle(hi2c);

    if ((h != NULL) && (h->owner != NULL)) {
        pm_i2c_hw_error(h->owner, (uint16_t)hi2c->ErrorCode,
                        i2c_progress(h));
    }
}

void pm_f1_i2c1_ev_irq(void)
{
    HAL_I2C_EV_IRQHandler(&s_i2c[0].hi2c);
}

void pm_f1_i2c1_er_irq(void)
{
    HAL_I2C_ER_IRQHandler(&s_i2c[0].hi2c);
}

#endif /* PM_ENABLE_I2C */
