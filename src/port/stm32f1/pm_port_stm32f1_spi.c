#include "pm_port_stm32f1.h"
#include "pm_f1_interrupts.h"
#include "pm_config.h"
#include "pm_osal.h"
#include "pm_spi.h"
#include "pm_track.h"
#include <string.h>

#if defined(PM_ENABLE_SPI)
/* ------------------------------------------------------------------- SPI */


typedef struct {
    SPI_TypeDef         *inst;
    IRQn_Type            irqn;
    SPI_HandleTypeDef    hspi;
    DMA_HandleTypeDef    hdma_rx;
    DMA_HandleTypeDef    hdma_tx;
    DMA_Channel_TypeDef *dma_rx_ch;
    DMA_Channel_TypeDef *dma_tx_ch;
    IRQn_Type            dma_rx_irqn;
    IRQn_Type            dma_tx_irqn;
    pm_spi_t            *owner;
    uint8_t              opened;
    uint8_t              dma;
} pm_f1_spi_t;

/* DMA request mapping for STM32F103 medium density (RM0008, table 78). */
static pm_f1_spi_t s_spi[PM_F1_SPI_COUNT] = {
    { .inst = SPI1, .irqn = SPI1_IRQn,
      .dma_rx_ch = DMA1_Channel2, .dma_tx_ch = DMA1_Channel3,
      .dma_rx_irqn = DMA1_Channel2_IRQn, .dma_tx_irqn = DMA1_Channel3_IRQn },
    { .inst = SPI2, .irqn = SPI2_IRQn,
      .dma_rx_ch = DMA1_Channel4, .dma_tx_ch = DMA1_Channel5,
      .dma_rx_irqn = DMA1_Channel4_IRQn, .dma_tx_irqn = DMA1_Channel5_IRQn },
};

static pm_f1_spi_t *spi_from_handle(SPI_HandleTypeDef *hspi)
{
    uint8_t i;

    for (i = 0u; i < PM_F1_SPI_COUNT; i++) {
        if (&s_spi[i].hspi == hspi) {
            return &s_spi[i];
        }
    }
    return NULL;
}

static void spi_clk_enable(uint8_t idx)
{
    if (idx == 0u) {
        __HAL_RCC_SPI1_CLK_ENABLE();
    } else {
        __HAL_RCC_SPI2_CLK_ENABLE();
    }
}

static uint32_t spi_bus_clock(uint8_t idx)
{
    return (idx == 0u) ? HAL_RCC_GetPCLK2Freq() : HAL_RCC_GetPCLK1Freq();
}

static uint32_t spi_prescaler_code(uint32_t div)
{
    switch (div) {
    case 2u:   return SPI_BAUDRATEPRESCALER_2;
    case 4u:   return SPI_BAUDRATEPRESCALER_4;
    case 8u:   return SPI_BAUDRATEPRESCALER_8;
    case 16u:  return SPI_BAUDRATEPRESCALER_16;
    case 32u:  return SPI_BAUDRATEPRESCALER_32;
    case 64u:  return SPI_BAUDRATEPRESCALER_64;
    case 128u: return SPI_BAUDRATEPRESCALER_128;
    case 256u:
    default:   return SPI_BAUDRATEPRESCALER_256;
    }
}

static void spi_gpio_init(const pm_f1_spi_pins_t *pins)
{
    GPIO_InitTypeDef init;

    pm_f1_gpio_clock_enable(pins->sck_port);
    pm_f1_gpio_clock_enable(pins->miso_port);
    pm_f1_gpio_clock_enable(pins->mosi_port);

    /* SCK / MOSI：主机输出，复用推挽。 */
    init.Mode  = GPIO_MODE_AF_PP;
    init.Pull  = GPIO_NOPULL;
    init.Speed = GPIO_SPEED_FREQ_HIGH;

    init.Pin = pins->sck_pin;
    HAL_GPIO_Init(pins->sck_port, &init);
    init.Pin = pins->mosi_pin;
    HAL_GPIO_Init(pins->mosi_port, &init);

    /* MISO：主机模式下由从机驱动，必须是输入。配成 AF_PP 会让主机输出级
       顶住线路（与 UART RX 同类错误）。RM0008 主机模式允许输入浮空或上拉，
       这里取上拉，未接从机时引脚不会浮空。 */
    init.Mode  = GPIO_MODE_INPUT;
    init.Pull  = GPIO_PULLUP;
    init.Speed = GPIO_SPEED_FREQ_HIGH;

    init.Pin = pins->miso_pin;
    HAL_GPIO_Init(pins->miso_port, &init);
}

static pm_err_t spi_dma_init(pm_f1_spi_t *h)
{
    __HAL_RCC_DMA1_CLK_ENABLE();

    h->hdma_rx.Instance                 = h->dma_rx_ch;
    h->hdma_rx.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    h->hdma_rx.Init.PeriphInc           = DMA_PINC_DISABLE;
    h->hdma_rx.Init.MemInc              = DMA_MINC_ENABLE;
    h->hdma_rx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    h->hdma_rx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    h->hdma_rx.Init.Mode                = DMA_NORMAL;
    h->hdma_rx.Init.Priority            = DMA_PRIORITY_HIGH;
    if (HAL_DMA_Init(&h->hdma_rx) != HAL_OK) {
        return PM_ERR_IO;
    }
    __HAL_LINKDMA(&h->hspi, hdmarx, h->hdma_rx);

    h->hdma_tx.Instance                 = h->dma_tx_ch;
    h->hdma_tx.Init.Direction           = DMA_MEMORY_TO_PERIPH;
    h->hdma_tx.Init.PeriphInc           = DMA_PINC_DISABLE;
    h->hdma_tx.Init.MemInc              = DMA_MINC_ENABLE;
    h->hdma_tx.Init.PeriphDataAlignment = DMA_PDATAALIGN_BYTE;
    h->hdma_tx.Init.MemDataAlignment    = DMA_MDATAALIGN_BYTE;
    h->hdma_tx.Init.Mode                = DMA_NORMAL;
    h->hdma_tx.Init.Priority            = DMA_PRIORITY_HIGH;
    if (HAL_DMA_Init(&h->hdma_tx) != HAL_OK) {
        (void)HAL_DMA_DeInit(&h->hdma_rx);
        return PM_ERR_IO;
    }
    __HAL_LINKDMA(&h->hspi, hdmatx, h->hdma_tx);

    HAL_NVIC_SetPriority(h->dma_rx_irqn, PM_F1_SPI_IRQ_PRIORITY, 0u);
    HAL_NVIC_EnableIRQ(h->dma_rx_irqn);
    HAL_NVIC_SetPriority(h->dma_tx_irqn, PM_F1_SPI_IRQ_PRIORITY, 0u);
    HAL_NVIC_EnableIRQ(h->dma_tx_irqn);
    return PM_OK;
}

static void spi_dma_deinit(pm_f1_spi_t *h)
{
    HAL_NVIC_DisableIRQ(h->dma_rx_irqn);
    HAL_NVIC_DisableIRQ(h->dma_tx_irqn);
    (void)HAL_DMA_DeInit(&h->hdma_tx);
    (void)HAL_DMA_DeInit(&h->hdma_rx);
}

#if defined(PM_ENABLE_TRACK)
/* Defined in the track section below; used by f1_spi_open() to refuse a pin
 * that a tracking sensor already owns. */
static bool track_uses_spi(uint8_t spi_id);
#endif

static pm_err_t f1_spi_open(void *ctx, pm_spi_t *s, const pm_spi_cfg_t *cfg,
                            uint32_t *actual_hz)
{
    const pm_f1_spi_ctx_t *c = (const pm_f1_spi_ctx_t *)ctx;
    const pm_f1_spi_pins_t *pins;
    pm_f1_spi_t *h;
    uint32_t pclk;
    uint32_t div = 2u;

    if ((c == NULL) || (s == NULL) || (cfg == NULL) || (actual_hz == NULL)) {
        return PM_ERR_NULL;
    }
    if ((cfg->hw_id >= PM_F1_SPI_COUNT) || (cfg->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }

    h = &s_spi[cfg->hw_id];
    if (h->opened != 0u) {
        return PM_ERR_BUSY;
    }
#if defined(PM_ENABLE_TRACK)
    if (track_uses_spi(cfg->hw_id)) {
        /* A tracking sensor owns one of this instance's pins. */
        return PM_ERR_CONFLICT;
    }
#endif

    pins = &c->pins[cfg->hw_id];
    if ((pins->sck_port == NULL) || (pins->miso_port == NULL) ||
        (pins->mosi_port == NULL)) {
        return PM_ERR_PARAM;
    }
    if (cfg->nss != PM_SPI_NSS_SOFT) {
        /* Both hardware NSS pins are taken on this board (PA4 NTC, PB12 KEY1). */
        return PM_ERR_PARAM;
    }

    spi_clk_enable(cfg->hw_id);
    spi_gpio_init(pins);

    pclk = spi_bus_clock(cfg->hw_id);
    while ((div < 256u) && ((pclk / div) > cfg->clock_hz)) {
        div <<= 1u;
    }

    h->hspi.Instance               = h->inst;
    h->hspi.Init.Mode              = SPI_MODE_MASTER;
    h->hspi.Init.Direction         = SPI_DIRECTION_2LINES;
    h->hspi.Init.DataSize          = SPI_DATASIZE_8BIT;
    h->hspi.Init.CLKPolarity       = ((cfg->mode == PM_SPI_MODE_2) ||
                                      (cfg->mode == PM_SPI_MODE_3))
                                         ? SPI_POLARITY_HIGH
                                         : SPI_POLARITY_LOW;
    h->hspi.Init.CLKPhase          = ((cfg->mode == PM_SPI_MODE_1) ||
                                      (cfg->mode == PM_SPI_MODE_3))
                                         ? SPI_PHASE_2EDGE
                                         : SPI_PHASE_1EDGE;
    h->hspi.Init.NSS               = SPI_NSS_SOFT;
    h->hspi.Init.BaudRatePrescaler = spi_prescaler_code(div);
    h->hspi.Init.FirstBit          = (cfg->bit_order == PM_SPI_LSB_FIRST)
                                         ? SPI_FIRSTBIT_LSB
                                         : SPI_FIRSTBIT_MSB;
    h->hspi.Init.TIMode            = SPI_TIMODE_DISABLE;
    h->hspi.Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;
    h->hspi.Init.CRCPolynomial     = 7u;

    if (HAL_SPI_Init(&h->hspi) != HAL_OK) {
        (void)HAL_SPI_DeInit(&h->hspi);
        return PM_ERR_IO;
    }

    if (cfg->use_dma) {
        if (spi_dma_init(h) != PM_OK) {
            (void)HAL_SPI_DeInit(&h->hspi);
            return PM_ERR_IO;
        }
        h->dma = 1u;
    }

    HAL_NVIC_SetPriority(h->irqn, PM_F1_SPI_IRQ_PRIORITY, 0u);
    HAL_NVIC_EnableIRQ(h->irqn);

    h->owner  = s;
    h->opened = 1u;
    *actual_hz = pclk / div;
    return PM_OK;
}

static void f1_spi_close(void *ctx, pm_spi_t *s)
{
    pm_f1_spi_t *h;

    PM_UNUSED(ctx);

    if (s == NULL) {
        return;
    }
    if (s->hw_id >= PM_F1_SPI_COUNT) {
        return;
    }
    h = &s_spi[s->hw_id];

    HAL_NVIC_DisableIRQ(h->irqn);
    if (h->dma != 0u) {
        spi_dma_deinit(h);
    }
    (void)HAL_SPI_DeInit(&h->hspi);

    h->owner  = NULL;
    h->opened = 0u;
    h->dma    = 0u;
}

static pm_err_t f1_spi_start(void *ctx, pm_spi_t *s, const uint8_t *tx,
                             uint8_t *rx, uint16_t len)
{
    pm_f1_spi_t *h;
    HAL_StatusTypeDef st;
    uint8_t *tx_mut;

    PM_UNUSED(ctx);

    if ((s == NULL) || (tx == NULL) || (rx == NULL) || (len == 0u)) {
        return PM_ERR_PARAM;
    }
    if (s->hw_id >= PM_F1_SPI_COUNT) {
        return PM_ERR_RANGE;
    }
    h = &s_spi[s->hw_id];

    /* HAL takes a non-const TX pointer but only reads from it. */
    tx_mut = (uint8_t *)(uintptr_t)tx;

    if (h->dma != 0u) {
        st = HAL_SPI_TransmitReceive_DMA(&h->hspi, tx_mut, rx, len);
    } else {
        st = HAL_SPI_TransmitReceive_IT(&h->hspi, tx_mut, rx, len);
    }
    if (st == HAL_OK) {
        return PM_OK;
    }
    return (st == HAL_BUSY) ? PM_ERR_BUSY : PM_ERR_IO;
}

/* Bytes already clocked, read from the HAL/DMA counters before an abort. */
static uint16_t spi_clocked(const pm_f1_spi_t *h)
{
    uint16_t total = h->hspi.RxXferSize;
    uint16_t remaining;

    if (h->dma != 0u) {
        remaining = (uint16_t)__HAL_DMA_GET_COUNTER(&h->hdma_rx);
    } else {
        remaining = h->hspi.RxXferCount;
    }
    return (remaining <= total) ? (uint16_t)(total - remaining) : total;
}

static pm_err_t f1_spi_abort(void *ctx, pm_spi_t *s, uint16_t *done)
{
    pm_f1_spi_t *h;

    PM_UNUSED(ctx);

    if ((s == NULL) || (done == NULL)) {
        return PM_ERR_NULL;
    }
    if (s->hw_id >= PM_F1_SPI_COUNT) {
        return PM_ERR_RANGE;
    }
    h = &s_spi[s->hw_id];

    *done = spi_clocked(h);
    if (HAL_SPI_Abort(&h->hspi) != HAL_OK) {
        *done = 0u;
        return PM_ERR_IO;
    }
    return PM_OK;
}

const pm_spi_ops_t pm_f1_spi_ops = {
    .open  = f1_spi_open,
    .close = f1_spi_close,
    .start = f1_spi_start,
    .abort = f1_spi_abort,
};

/* ------------------------------------------------------------- HAL events */

void pm_f1_spi_tx_rx_complete(SPI_HandleTypeDef *hspi)
{
    pm_f1_spi_t *h = spi_from_handle(hspi);

    if ((h != NULL) && (h->owner != NULL)) {
        pm_spi_hw_done(h->owner, hspi->RxXferSize);
    }
}

void pm_f1_spi_error(SPI_HandleTypeDef *hspi)
{
    pm_f1_spi_t *h = spi_from_handle(hspi);

    if (h == NULL) {
        return;
    }
    if (h->owner != NULL) {
        pm_spi_hw_error(h->owner, (uint16_t)hspi->ErrorCode, spi_clocked(h));
    }
}

void pm_f1_spi1_irq(void)
{
    HAL_SPI_IRQHandler(&s_spi[0].hspi);
}

void pm_f1_spi2_irq(void)
{
    HAL_SPI_IRQHandler(&s_spi[1].hspi);
}

void pm_f1_dma1_channel2_irq(void)
{
    HAL_DMA_IRQHandler(&s_spi[0].hdma_rx);
}

void pm_f1_dma1_channel3_irq(void)
{
    HAL_DMA_IRQHandler(&s_spi[0].hdma_tx);
}

void pm_f1_dma1_channel4_irq(void)
{
    HAL_DMA_IRQHandler(&s_spi[1].hdma_rx);
}

void pm_f1_dma1_channel5_irq(void)
{
    HAL_DMA_IRQHandler(&s_spi[1].hdma_tx);
}

#endif /* PM_ENABLE_SPI */

#if defined(PM_ENABLE_TRACK)
/* ----------------------------------------------------------------- TRACK */


typedef struct {
    uint8_t opened;
} pm_f1_track_t;

static pm_f1_track_t s_track[PM_F1_TRACK_COUNT];

static bool track_uses_spi(uint8_t spi_id)
{
    uint8_t i;
    uint8_t n = (pm_f1_track_ctx.count < PM_F1_TRACK_COUNT)
                    ? pm_f1_track_ctx.count
                    : PM_F1_TRACK_COUNT;

    for (i = 0u; i < n; i++) {
        if ((s_track[i].opened != 0u) &&
            (pm_f1_track_ctx.pins[i].spi_hw_id == spi_id)) {
            return true;
        }
    }
    return false;
}

static pm_err_t f1_track_open(void *ctx, pm_track_t *t,
                              const pm_track_cfg_t *cfg)
{
    const pm_f1_track_ctx_t  *c = (const pm_f1_track_ctx_t *)ctx;
    const pm_f1_track_pins_t *pins;
    GPIO_InitTypeDef          init;

    if ((c == NULL) || (t == NULL) || (cfg == NULL)) {
        return PM_ERR_NULL;
    }
    if ((cfg->hw_id >= PM_F1_TRACK_COUNT) || (cfg->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }
    if (s_track[cfg->hw_id].opened != 0u) {
        return PM_ERR_BUSY;
    }

    pins = &c->pins[cfg->hw_id];
    if ((pins->port == NULL) || (pins->pin == 0u)) {
        return PM_ERR_PARAM;
    }
#if defined(PM_ENABLE_SPI)
    if ((pins->spi_hw_id < PM_F1_SPI_COUNT) &&
        (s_spi[pins->spi_hw_id].opened != 0u)) {
        return PM_ERR_CONFLICT;   /* PB14 is SPI2_MISO */
    }
#endif

    pm_f1_gpio_clock_enable(pins->port);
    init.Pin   = pins->pin;
    init.Mode  = GPIO_MODE_INPUT;
    init.Pull  = GPIO_PULLUP;     /* the sensor is open-drain / open-collector */
    init.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(pins->port, &init);

    s_track[cfg->hw_id].opened = 1u;
    return PM_OK;
}

static void f1_track_close(void *ctx, pm_track_t *t)
{
    const pm_f1_track_ctx_t *c = (const pm_f1_track_ctx_t *)ctx;

    if ((c == NULL) || (t == NULL) || (t->hw_id >= PM_F1_TRACK_COUNT) ||
        (t->hw_id >= c->count)) {
        return;
    }
    if (s_track[t->hw_id].opened == 0u) {
        return;
    }

    HAL_GPIO_DeInit(c->pins[t->hw_id].port, c->pins[t->hw_id].pin);
    s_track[t->hw_id].opened = 0u;
}

static pm_err_t f1_track_read(void *ctx, pm_track_t *t, bool *high)
{
    const pm_f1_track_ctx_t  *c = (const pm_f1_track_ctx_t *)ctx;
    const pm_f1_track_pins_t *pins;

    if ((c == NULL) || (t == NULL) || (high == NULL)) {
        return PM_ERR_NULL;
    }
    if ((t->hw_id >= PM_F1_TRACK_COUNT) || (t->hw_id >= c->count)) {
        return PM_ERR_NULL;
    }
    if (s_track[t->hw_id].opened == 0u) {
        return PM_ERR_STATE;
    }

    pins  = &c->pins[t->hw_id];
    *high = (HAL_GPIO_ReadPin(pins->port, pins->pin) == GPIO_PIN_SET);
    return PM_OK;
}

const pm_track_ops_t pm_f1_track_ops = {
    .open  = f1_track_open,
    .close = f1_track_close,
    .read  = f1_track_read,
};

#endif /* PM_ENABLE_TRACK */
