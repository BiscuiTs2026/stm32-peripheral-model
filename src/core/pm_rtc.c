/*
 * pm_rtc.c - lifecycle for a seconds counter served by the port.
 */
#include "pm_rtc.h"
#include <string.h>

#define PM_RTC_STATE_UNINIT 0u
#define PM_RTC_STATE_READY  1u
#define PM_RTC_MAGIC        0x52544331u   /* "RTC1" */

pm_err_t pm_rtc_init(pm_rtc_t *r, const pm_rtc_cfg_t *cfg)
{
    const pm_port_t *port;
    pm_err_t rc;
    bool was_running = false;

    if ((r == NULL) || (cfg == NULL)) {
        return PM_ERR_NULL;
    }
    if (cfg->fallback_epoch == 0u) {
        return PM_ERR_PARAM;
    }
    if ((r->magic == PM_RTC_MAGIC) && (r->state == PM_RTC_STATE_READY)) {
        return PM_ERR_BUSY;
    }

    port = pm_port_get();
    if ((port == NULL) || (port->rtc == NULL)) {
        return PM_ERR_STATE;
    }
    if (cfg->hw_id >= port->rtc_count) {
        return PM_ERR_RANGE;
    }

    (void)memset(r, 0, sizeof(*r));
    r->hw_id    = cfg->hw_id;
    r->ops      = port->rtc;
    r->port_ctx = port->rtc_ctx;

    rc = r->ops->open(r->port_ctx, r, cfg, &was_running);
    if (rc != PM_OK) {
        r->ops = NULL;
        return rc;
    }

    /* A cold backup domain holds an undefined counter; seed it once. */
    if (!was_running) {
        rc = r->ops->set_seconds(r->port_ctx, r, cfg->fallback_epoch);
        if (rc != PM_OK) {
            r->ops->close(r->port_ctx, r);
            r->ops = NULL;
            return rc;
        }
    }

    r->state = PM_RTC_STATE_READY;
    r->magic = PM_RTC_MAGIC;
    return PM_OK;
}

pm_err_t pm_rtc_deinit(pm_rtc_t *r)
{
    if (r == NULL) {
        return PM_ERR_NULL;
    }
    if (r->state != PM_RTC_STATE_READY) {
        return PM_OK;
    }

    r->ops->close(r->port_ctx, r);
    (void)memset(r, 0, sizeof(*r));
    return PM_OK;
}

pm_err_t pm_rtc_now(pm_rtc_t *r, uint32_t *epoch)
{
    if ((r == NULL) || (epoch == NULL)) {
        return PM_ERR_NULL;
    }
    if (r->state != PM_RTC_STATE_READY) {
        return PM_ERR_STATE;
    }
    return r->ops->get_seconds(r->port_ctx, r, epoch);
}

pm_err_t pm_rtc_set(pm_rtc_t *r, uint32_t epoch)
{
    if (r == NULL) {
        return PM_ERR_NULL;
    }
    if (r->state != PM_RTC_STATE_READY) {
        return PM_ERR_STATE;
    }
    if (epoch == 0u) {
        return PM_ERR_PARAM;
    }
    return r->ops->set_seconds(r->port_ctx, r, epoch);
}

bool pm_rtc_is_ready(const pm_rtc_t *r)
{
    return (r != NULL) && (r->state == PM_RTC_STATE_READY);
}
