/*
 * pm_bkp.c - lifecycle and index checks for the backup registers.
 */
#include "pm_bkp.h"
#include <string.h>

#define PM_BKP_STATE_UNINIT 0u
#define PM_BKP_STATE_READY  1u
#define PM_BKP_MAGIC        0x424B5031u   /* "BKP1" */

pm_err_t pm_bkp_init(pm_bkp_t *b, const pm_bkp_cfg_t *cfg)
{
    const pm_port_t *port;
    pm_err_t rc;

    if ((b == NULL) || (cfg == NULL)) {
        return PM_ERR_NULL;
    }
    if (cfg->count == 0u) {
        return PM_ERR_PARAM;
    }
    if ((b->magic == PM_BKP_MAGIC) && (b->state == PM_BKP_STATE_READY)) {
        return PM_ERR_BUSY;
    }

    port = pm_port_get();
    if ((port == NULL) || (port->bkp == NULL)) {
        return PM_ERR_STATE;
    }
    if (cfg->hw_id >= port->bkp_count) {
        return PM_ERR_RANGE;
    }

    (void)memset(b, 0, sizeof(*b));
    b->hw_id    = cfg->hw_id;
    b->count    = cfg->count;
    b->ops      = port->bkp;
    b->port_ctx = port->bkp_ctx;

    rc = b->ops->open(b->port_ctx, b, cfg);
    if (rc != PM_OK) {
        b->ops = NULL;
        return rc;
    }

    b->state = PM_BKP_STATE_READY;
    b->magic = PM_BKP_MAGIC;
    return PM_OK;
}

pm_err_t pm_bkp_deinit(pm_bkp_t *b)
{
    if (b == NULL) {
        return PM_ERR_NULL;
    }
    if (b->state != PM_BKP_STATE_READY) {
        return PM_OK;
    }

    b->ops->close(b->port_ctx, b);
    (void)memset(b, 0, sizeof(*b));
    return PM_OK;
}

pm_err_t pm_bkp_read(pm_bkp_t *b, uint8_t index, uint16_t *value)
{
    if ((b == NULL) || (value == NULL)) {
        return PM_ERR_NULL;
    }
    if (b->state != PM_BKP_STATE_READY) {
        return PM_ERR_STATE;
    }
    if (index >= b->count) {
        return PM_ERR_RANGE;
    }
    return b->ops->read(b->port_ctx, b, index, value);
}

pm_err_t pm_bkp_write(pm_bkp_t *b, uint8_t index, uint16_t value)
{
    if (b == NULL) {
        return PM_ERR_NULL;
    }
    if (b->state != PM_BKP_STATE_READY) {
        return PM_ERR_STATE;
    }
    if (index >= b->count) {
        return PM_ERR_RANGE;
    }
    return b->ops->write(b->port_ctx, b, index, value);
}

uint8_t pm_bkp_count(const pm_bkp_t *b)
{
    if ((b == NULL) || (b->state != PM_BKP_STATE_READY)) {
        return 0u;
    }
    return b->count;
}
