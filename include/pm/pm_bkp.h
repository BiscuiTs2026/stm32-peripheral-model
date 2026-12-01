/*
 * pm_bkp.h - 16-bit backup-domain data registers (BKP_DR1..DR10 on F1).
 *
 * Contract (docs/00-contract.md section 26):
 *  - The backup domain is a small, battery-backed store that survives reset
 *    and standby as long as VBAT/3V3 stays present. It is not flash: values
 *    are lost when the backup domain is powered down.
 *  - init() enables write access; the values themselves are never cleared by
 *    this model.
 *  - `index` is 0-based and must be < count. Reading an untouched register
 *    returns 0 on F1.
 */
#ifndef PM_BKP_H
#define PM_BKP_H

#include "pm_common.h"
#include "pm_err.h"
#include "pm_port.h"

struct pm_bkp {
    uint32_t magic;
    uint8_t  state;
    uint8_t  hw_id;
    uint8_t  count;
    uint8_t  reserved;
    const pm_bkp_ops_t *ops;
    void               *port_ctx;
};

/* Opens the backup block. Returns PM_ERR_PARAM for count == 0,
 * PM_ERR_RANGE for an unknown hw_id or a count larger than the port
 * supports, PM_ERR_BUSY when already open and PM_ERR_STATE when the build
 * has no BKP backend. */
pm_err_t pm_bkp_init(pm_bkp_t *b, const pm_bkp_cfg_t *cfg);

/* Releases the object. Stored values are left untouched. Idempotent. */
pm_err_t pm_bkp_deinit(pm_bkp_t *b);

pm_err_t pm_bkp_read(pm_bkp_t *b, uint8_t index, uint16_t *value);
pm_err_t pm_bkp_write(pm_bkp_t *b, uint8_t index, uint16_t value);

/* Number of registers in this block, 0 for an uninitialised object. */
uint8_t pm_bkp_count(const pm_bkp_t *b);

#endif /* PM_BKP_H */
