/*
 * pm_adc_scan.c - scan + DMA ADC model, independent of any vendor header.
 *
 * The port owns the sequencer and the DMA channel; it delivers the completed
 * rank array through pm_adc_scan_hw_done(). The model owns validation, the
 * one-scan-at-a-time rule and the cached values.
 */
#include "pm_adc_scan.h"

#include <string.h>

#define PM_ADC_SCAN_STATE_UNINIT 0u
#define PM_ADC_SCAN_STATE_READY  1u
#define PM_ADC_SCAN_MAGIC        0x41534D31u   /* "ASM1" */

static bool cfg_valid(const pm_adc_scan_cfg_t *cfg)
{
    return (cfg->count >= 1u) && (cfg->count <= PM_ADC_SCAN_MAX) &&
           (cfg->sample_time <= PM_ADC_SAMPLE_239CYCLES_5) &&
           (cfg->vref_mv >= 1000u) && (cfg->vref_mv <= 5000u);
}

pm_err_t pm_adc_scan_init(pm_adc_scan_t *s, const pm_adc_scan_cfg_t *cfg)
{
    const pm_port_t *port;
    pm_err_t rc;

    if ((s == NULL) || (cfg == NULL)) {
        return PM_ERR_NULL;
    }
    if (!cfg_valid(cfg)) {
        return PM_ERR_PARAM;
    }
    if ((s->magic == PM_ADC_SCAN_MAGIC) &&
        (s->state == PM_ADC_SCAN_STATE_READY)) {
        return PM_ERR_BUSY;
    }

    port = pm_port_get();
    if ((port == NULL) || (port->adc_scan == NULL)) {
        return PM_ERR_STATE;
    }
    if (cfg->hw_id >= port->adc_scan_count) {
        return PM_ERR_RANGE;
    }

    (void)memset(s, 0, sizeof(*s));
    s->hw_id    = cfg->hw_id;
    s->count    = cfg->count;
    s->vref_mv  = cfg->vref_mv;
    s->ops      = port->adc_scan;
    s->port_ctx = port->adc_scan_ctx;

    rc = s->ops->open(s->port_ctx, s, cfg);
    if (rc != PM_OK) {
        s->ops = NULL;
        return rc;
    }

    s->state = PM_ADC_SCAN_STATE_READY;
    s->magic = PM_ADC_SCAN_MAGIC;
    return PM_OK;
}

pm_err_t pm_adc_scan_deinit(pm_adc_scan_t *s)
{
    if (s == NULL) {
        return PM_ERR_NULL;
    }
    if (s->state != PM_ADC_SCAN_STATE_READY) {
        return PM_OK;
    }
    if (s->active != 0u) {
        (void)s->ops->abort(s->port_ctx, s);
        s->active = 0u;
    }
    s->ops->close(s->port_ctx, s);
    s->state = PM_ADC_SCAN_STATE_UNINIT;
    s->magic = 0u;
    s->ops   = NULL;
    return PM_OK;
}

pm_err_t pm_adc_scan_start(pm_adc_scan_t *s)
{
    pm_err_t rc;

    if (s == NULL) {
        return PM_ERR_NULL;
    }
    if (s->state != PM_ADC_SCAN_STATE_READY) {
        return PM_ERR_STATE;
    }
    if (s->active != 0u) {
        return PM_ERR_BUSY;
    }

    s->done  = 0u;
    s->error = 0u;
    s->active = 1u;
    rc = s->ops->start(s->port_ctx, s);
    if (rc != PM_OK) {
        s->active = 0u;
    }
    return rc;
}

pm_err_t pm_adc_scan_read(pm_adc_scan_t *s, uint16_t *out, uint8_t cap)
{
    uint8_t i;

    if ((s == NULL) || (out == NULL)) {
        return PM_ERR_NULL;
    }
    if (s->state != PM_ADC_SCAN_STATE_READY) {
        return PM_ERR_STATE;
    }
    if (cap < s->count) {
        return PM_ERR_PARAM;
    }
    if (s->error != 0u) {
        return PM_ERR_IO;
    }
    if (s->done == 0u) {
        return PM_ERR_AGAIN;
    }

    for (i = 0u; i < s->count; i++) {
        out[i] = s->value[i];
    }
    return PM_OK;
}

uint16_t pm_adc_scan_to_mv(const pm_adc_scan_t *s, uint16_t raw)
{
    uint32_t vref = ((s != NULL) && (s->vref_mv >= 1000u) &&
                     (s->vref_mv <= 5000u))
                        ? s->vref_mv
                        : 3300u;

    raw = (raw > 4095u) ? 4095u : raw;
    return (uint16_t)(((uint32_t)raw * vref + 2047u) / 4095u);
}

void pm_adc_scan_hw_done(pm_adc_scan_t *s, const uint16_t *values,
                         uint8_t count)
{
    uint8_t i;

    if ((s == NULL) || (s->state != PM_ADC_SCAN_STATE_READY)) {
        return;
    }
    if ((values == NULL) || (count < s->count)) {
        pm_adc_scan_hw_error(s, 0u);
        return;
    }

    for (i = 0u; i < s->count; i++) {
        s->value[i] = (values[i] > 4095u) ? 4095u : values[i];
    }
    s->error  = 0u;
    PM_BARRIER();
    s->done   = 1u;
    s->active = 0u;
    s->scans++;
}

void pm_adc_scan_hw_error(pm_adc_scan_t *s, uint16_t hw_error_mask)
{
    (void)hw_error_mask;
    if ((s == NULL) || (s->state != PM_ADC_SCAN_STATE_READY)) {
        return;
    }
    s->errors++;
    s->error  = 1u;
    PM_BARRIER();
    s->done   = 1u;      /* read() now reports PM_ERR_IO */
    s->active = 0u;
}
