/*
 * pm_rtc.h - seconds counter backed by the chip RTC domain.
 *
 * Epoch: seconds since 2000-01-01 00:00:00 (see pm_time.h).
 *
 * Contract (docs/00-contract.md section 25):
 *  - init() asks the port to power the backup domain and select the clock
 *    source. When the domain was not already running the core loads
 *    cfg->fallback_epoch, so a cold start never exposes a garbage time.
 *  - The counter is 32 bits and keeps running while the main clock tree is
 *    reconfigured; deinit() releases the object but does not stop the RTC.
 *  - A chip without an RTC backend returns PM_ERR_STATE; an unknown hw_id
 *    returns PM_ERR_RANGE.
 */
#ifndef PM_RTC_H
#define PM_RTC_H

#include "pm_common.h"
#include "pm_err.h"
#include "pm_port.h"
#include <stdbool.h>

struct pm_rtc {
    uint32_t magic;
    uint8_t  state;
    uint8_t  hw_id;
    uint8_t  reserved[2];
    const pm_rtc_ops_t *ops;
    void               *port_ctx;
};

/* Opens the RTC domain. Returns PM_ERR_PARAM for a zero fallback epoch,
 * PM_ERR_RANGE for an unknown hw_id, PM_ERR_BUSY when already open,
 * PM_ERR_STATE when the build has no RTC backend and PM_ERR_IO when the
 * clock source does not start. */
pm_err_t pm_rtc_init(pm_rtc_t *r, const pm_rtc_cfg_t *cfg);

/* Releases the object. The hardware counter keeps running. Idempotent. */
pm_err_t pm_rtc_deinit(pm_rtc_t *r);

/* Reads the live counter. */
pm_err_t pm_rtc_now(pm_rtc_t *r, uint32_t *epoch);

/* Writes the counter (e.g. after a host command sets the date). */
pm_err_t pm_rtc_set(pm_rtc_t *r, uint32_t epoch);

bool pm_rtc_is_ready(const pm_rtc_t *r);

#endif /* PM_RTC_H */
