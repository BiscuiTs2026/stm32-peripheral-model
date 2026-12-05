/* ADC1 single conversion and DMA sequencer share one hardware owner. */
#include "pm_port_stm32f1.h"

#if defined(PM_ENABLE_ADC) || defined(PM_ENABLE_ADC_SCAN)
#include "pm_config.h"
#include "pm_f1_interrupts.h"
#if defined(PM_ENABLE_ADC)
#include "pm_adc.h"
#endif
#if defined(PM_ENABLE_ADC_SCAN)
#include "pm_adc_scan.h"
#endif

static ADC_HandleTypeDef s_adc = { .Instance = ADC1 };
static pm_adc_t *s_single;
static pm_adc_scan_t *s_scan;

#if defined(PM_ENABLE_ADC_SCAN)
static DMA_HandleTypeDef s_scan_dma = { .Instance = DMA1_Channel1 };
static uint32_t s_values[PM_ADC_SCAN_MAX];
#endif

static uint32_t adc_sample_to_hal(pm_adc_sample_t sample)
{
    switch (sample) {
    case PM_ADC_SAMPLE_1CYCLE_5:    return ADC_SAMPLETIME_1CYCLE_5;
    case PM_ADC_SAMPLE_7CYCLES_5:   return ADC_SAMPLETIME_7CYCLES_5;
    case PM_ADC_SAMPLE_13CYCLES_5:  return ADC_SAMPLETIME_13CYCLES_5;
    case PM_ADC_SAMPLE_28CYCLES_5:  return ADC_SAMPLETIME_28CYCLES_5;
    case PM_ADC_SAMPLE_41CYCLES_5:  return ADC_SAMPLETIME_41CYCLES_5;
    case PM_ADC_SAMPLE_55CYCLES_5:  return ADC_SAMPLETIME_55CYCLES_5;
    case PM_ADC_SAMPLE_71CYCLES_5:  return ADC_SAMPLETIME_71CYCLES_5;
    case PM_ADC_SAMPLE_239CYCLES_5:
    default:                        return ADC_SAMPLETIME_239CYCLES_5;
    }
}

static void adc_gpio_init(const pm_f1_adc_channel_t *ch)
{
    GPIO_InitTypeDef init;

    pm_f1_gpio_clock_enable(ch->port);

    init.Pin   = ch->pin;
    init.Mode  = GPIO_MODE_ANALOG;
    init.Pull  = GPIO_NOPULL;
    init.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(ch->port, &init);
}

/* ADCCLK must stay at or below 14 MHz. With PCLK2 = 72 MHz, /6 gives 12 MHz. */
static void adc_clock_config(void)
{
    RCC_PeriphCLKInitTypeDef pclk = {0};

    pclk.PeriphClockSelection = RCC_PERIPHCLK_ADC;
    pclk.AdcClockSelection    = RCC_ADCPCLK2_DIV6;
    (void)HAL_RCCEx_PeriphCLKConfig(&pclk);
}

static pm_err_t adc_open(const pm_f1_adc_ctx_t *board, uint8_t hw_id,
                         const uint8_t *channels, uint8_t count, pm_adc_sample_t sample)
{
    uint8_t rank;
    ADC_ChannelConfTypeDef channel = {0};

    if (hw_id >= PM_F1_ADC_COUNT) {
        return PM_ERR_RANGE;
    }
    if ((s_single != NULL) || (s_scan != NULL)) {
        return PM_ERR_BUSY;
    }
    for (rank = 0u; rank < count; ++rank) {
        if (channels[rank] >= board->count) {
            return PM_ERR_RANGE;
        }
        if ((board->channels[channels[rank]].port == NULL) ||
            (board->channels[channels[rank]].pin == 0u)) {
            return PM_ERR_PARAM;
        }
    }

    __HAL_RCC_ADC1_CLK_ENABLE();
    adc_clock_config();
    s_adc.Init.ScanConvMode = (count > 1u) ? ADC_SCAN_ENABLE : ADC_SCAN_DISABLE;
    s_adc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    s_adc.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    s_adc.Init.NbrOfConversion = count;
    if (HAL_ADC_Init(&s_adc) != HAL_OK) {
        return PM_ERR_IO;
    }

    channel.SamplingTime = adc_sample_to_hal(sample);
    for (rank = 0u; rank < count; ++rank) {
        const pm_f1_adc_channel_t *entry = &board->channels[channels[rank]];

        adc_gpio_init(entry);
        channel.Channel = entry->hal_channel;
        channel.Rank = ADC_REGULAR_RANK_1 + rank;
        if (HAL_ADC_ConfigChannel(&s_adc, &channel) != HAL_OK) {
            (void)HAL_ADC_DeInit(&s_adc);
            return PM_ERR_IO;
        }
    }
    if (HAL_ADCEx_Calibration_Start(&s_adc) != HAL_OK) {
        (void)HAL_ADC_DeInit(&s_adc);
        return PM_ERR_IO;
    }
    return PM_OK;
}

#if defined(PM_ENABLE_ADC)
static pm_err_t adc_single_open(void *ctx, pm_adc_t *owner, const pm_adc_cfg_t *cfg)
{
    pm_err_t rc = adc_open(ctx, cfg->hw_id, &cfg->channel, 1u, cfg->sample_time);

    if (rc == PM_OK) {
        s_single = owner;
        HAL_NVIC_SetPriority(ADC1_2_IRQn, PM_F1_ADC_IRQ_PRIORITY, 0u);
        HAL_NVIC_ClearPendingIRQ(ADC1_2_IRQn);
        HAL_NVIC_EnableIRQ(ADC1_2_IRQn);
    }
    return rc;
}

static void adc_single_close(void *ctx, pm_adc_t *owner)
{
    PM_UNUSED(ctx);
    PM_UNUSED(owner);
    HAL_NVIC_DisableIRQ(ADC1_2_IRQn);
    (void)HAL_ADC_Stop_IT(&s_adc);
    (void)HAL_ADC_DeInit(&s_adc);
    HAL_NVIC_ClearPendingIRQ(ADC1_2_IRQn);
    s_single = NULL;
}

static pm_err_t adc_single_start(void *ctx, pm_adc_t *owner)
{
    PM_UNUSED(ctx);
    PM_UNUSED(owner);
    return (HAL_ADC_Start_IT(&s_adc) == HAL_OK) ? PM_OK : PM_ERR_BUSY;
}

static pm_err_t adc_single_abort(void *ctx, pm_adc_t *owner)
{
    PM_UNUSED(ctx);
    PM_UNUSED(owner);
    return (HAL_ADC_Stop_IT(&s_adc) == HAL_OK) ? PM_OK : PM_ERR_IO;
}

const pm_adc_ops_t pm_f1_adc_ops = {
    .open = adc_single_open,
    .close = adc_single_close,
    .start = adc_single_start,
    .abort = adc_single_abort,
};

void pm_f1_adc1_2_irq(void)
{
    if (s_single != NULL) {
        HAL_ADC_IRQHandler(&s_adc);
    }
}
#endif

#if defined(PM_ENABLE_ADC_SCAN)
static pm_err_t adc_scan_open(void *ctx, pm_adc_scan_t *owner,
                              const pm_adc_scan_cfg_t *cfg)
{
    pm_err_t rc = adc_open(ctx, cfg->hw_id, cfg->channels, cfg->count, cfg->sample_time);

    if (rc != PM_OK) {
        return rc;
    }
    __HAL_RCC_DMA1_CLK_ENABLE();
    s_scan_dma.Init.Direction = DMA_PERIPH_TO_MEMORY;
    s_scan_dma.Init.PeriphInc = DMA_PINC_DISABLE;
    s_scan_dma.Init.MemInc = DMA_MINC_ENABLE;
    s_scan_dma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    s_scan_dma.Init.MemDataAlignment = DMA_MDATAALIGN_WORD;
    s_scan_dma.Init.Mode = DMA_NORMAL;
    s_scan_dma.Init.Priority = DMA_PRIORITY_HIGH;
    if (HAL_DMA_Init(&s_scan_dma) != HAL_OK) {
        (void)HAL_ADC_DeInit(&s_adc);
        return PM_ERR_IO;
    }
    __HAL_LINKDMA(&s_adc, DMA_Handle, s_scan_dma);
    s_scan = owner;
    HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, PM_F1_ADC_IRQ_PRIORITY, 0u);
    HAL_NVIC_ClearPendingIRQ(DMA1_Channel1_IRQn);
    HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);
    return PM_OK;
}

static void adc_scan_close(void *ctx, pm_adc_scan_t *owner)
{
    PM_UNUSED(ctx);
    PM_UNUSED(owner);
    HAL_NVIC_DisableIRQ(DMA1_Channel1_IRQn);
    (void)HAL_ADC_DeInit(&s_adc);
    (void)HAL_DMA_DeInit(&s_scan_dma);
    s_adc.DMA_Handle = NULL;
    s_scan = NULL;
    HAL_NVIC_ClearPendingIRQ(DMA1_Channel1_IRQn);
}

static pm_err_t adc_scan_start(void *ctx, pm_adc_scan_t *owner)
{
    PM_UNUSED(ctx);
    return (HAL_ADC_Start_DMA(&s_adc, s_values, owner->count) == HAL_OK) ?
           PM_OK : PM_ERR_IO;
}

static pm_err_t adc_scan_abort(void *ctx, pm_adc_scan_t *owner)
{
    HAL_StatusTypeDef status;

    PM_UNUSED(ctx);
    PM_UNUSED(owner);
    HAL_NVIC_DisableIRQ(DMA1_Channel1_IRQn);
    status = HAL_ADC_Stop_DMA(&s_adc);
    HAL_NVIC_ClearPendingIRQ(DMA1_Channel1_IRQn);
    HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);
    return (status == HAL_OK) ? PM_OK : PM_ERR_IO;
}

const pm_adc_scan_ops_t pm_f1_adc_scan_ops = {
    .open = adc_scan_open,
    .close = adc_scan_close,
    .start = adc_scan_start,
    .abort = adc_scan_abort,
};

void pm_f1_dma1_channel1_irq(void)
{
    if (s_scan != NULL) {
        HAL_DMA_IRQHandler(&s_scan_dma);
    }
}
#endif

void pm_f1_adc_conversion_complete(ADC_HandleTypeDef *handle)
{
    if (handle != &s_adc) {
        return;
    }
#if defined(PM_ENABLE_ADC)
    if (s_single != NULL) {
        pm_adc_hw_done(s_single, (uint16_t)HAL_ADC_GetValue(handle));
        return;
    }
#endif
#if defined(PM_ENABLE_ADC_SCAN)
    if ((s_scan != NULL) && (s_scan->active != 0u)) {
        uint16_t values[PM_ADC_SCAN_MAX];
        uint8_t rank;

        for (rank = 0u; rank < s_scan->count; ++rank) {
            values[rank] = (uint16_t)s_values[rank];
        }
        pm_adc_scan_hw_done(s_scan, values, s_scan->count);
    }
#endif
}

void pm_f1_adc_error(ADC_HandleTypeDef *handle)
{
    if (handle != &s_adc) {
        return;
    }
#if defined(PM_ENABLE_ADC)
    if (s_single != NULL) {
        pm_adc_hw_error(s_single, (uint16_t)handle->ErrorCode);
        return;
    }
#endif
#if defined(PM_ENABLE_ADC_SCAN)
    if ((s_scan != NULL) && (s_scan->active != 0u)) {
        pm_adc_scan_hw_error(s_scan, (uint16_t)handle->ErrorCode);
    }
#endif
}
#endif
