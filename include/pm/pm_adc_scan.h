/*
 * pm_adc_scan.h - multi-channel scan + DMA ADC model API.
 *
 * Lifecycle: init -> start -> (read)* -> deinit. One scan covers cfg->count
 * channels in rank order; the port reports completion through
 * pm_adc_scan_hw_done(), called from the DMA completion ISR. The model never
 * blocks and never calls user code from the ISR.
 *
 * This is the scan counterpart of pm_adc.h; the single-shot model is kept
 * unchanged so existing boards keep their polling path.
 */
#ifndef PM_ADC_SCAN_H
#define PM_ADC_SCAN_H

#include "pm_common.h"
#include "pm_err.h"
#include "pm_port.h"

struct pm_adc_scan {
    uint32_t magic;
    uint8_t  state;
    uint8_t  hw_id;
    uint8_t  count;
    uint16_t vref_mv;

    volatile uint8_t  active;      /* 1 while a scan is in flight */
    volatile uint8_t  done;        /* 1 after the first completed scan */
    volatile uint8_t  error;       /* 1 when the last scan failed */
    volatile uint16_t value[PM_ADC_SCAN_MAX];

    const pm_adc_scan_ops_t *ops;
    void                    *port_ctx;
    unsigned long            scans;
    unsigned long            errors;
};

/* Opens the instance described by cfg. Returns PM_ERR_PARAM for an invalid
 * count/sample time/reference, PM_ERR_RANGE for an unknown hw_id,
 * PM_ERR_STATE when the port has no scan backend, PM_ERR_BUSY when the object
 * or the instance is already open. */
pm_err_t pm_adc_scan_init(pm_adc_scan_t *s, const pm_adc_scan_cfg_t *cfg);

/* Stops a scan in flight and releases the instance. Idempotent. */
pm_err_t pm_adc_scan_deinit(pm_adc_scan_t *s);

/* Starts one scan. PM_ERR_BUSY while the previous scan has not completed. */
pm_err_t pm_adc_scan_start(pm_adc_scan_t *s);

/* Copies the last completed scan in rank order. `cap` must be >= cfg->count.
 * Returns PM_ERR_AGAIN until the first scan completes, PM_ERR_IO when the
 * last scan reported an error. */
pm_err_t pm_adc_scan_read(pm_adc_scan_t *s, uint16_t *out, uint8_t cap);

/* raw * vref_mv / 4095, rounded. */
uint16_t pm_adc_scan_to_mv(const pm_adc_scan_t *s, uint16_t raw);

/* -------------------------------------------------- ISR-side internal hooks */
void pm_adc_scan_hw_done(pm_adc_scan_t *s, const uint16_t *values,
                         uint8_t count);
void pm_adc_scan_hw_error(pm_adc_scan_t *s, uint16_t hw_error_mask);

#endif /* PM_ADC_SCAN_H */
