/*
 * pm_time.h - calendar conversion shared by the RTC model and applications.
 *
 * Epoch: seconds since 2000-01-01 00:00:00. The STM32F1 RTC counter is 32
 * bits, so the representable range ends on 2136-02-07; the helpers below
 * restrict civil input to 2000..2135 to stay inside it.
 *
 * Pure logic: no vendor type, no register access, no OSAL call.
 */
#ifndef PM_TIME_H
#define PM_TIME_H

#include "pm_common.h"
#include "pm_err.h"

#define PM_TIME_EPOCH_YEAR 2000u

typedef struct {
    uint16_t year;    /* full year, e.g. 2026 */
    uint8_t  month;   /* 1..12 */
    uint8_t  day;     /* 1..31, validated against the month */
    uint8_t  hour;    /* 0..23 */
    uint8_t  minute;  /* 0..59 */
    uint8_t  second;  /* 0..59 */
    uint8_t  weekday; /* 0 = Monday ... 6 = Sunday */
} pm_datetime_t;

/* Days in `month` for `year` (leap-year aware). Returns 0 for month 0 or 13. */
uint8_t pm_time_days_in_month(uint16_t year, uint8_t month);

/* Converts seconds since 2000-01-01 to civil time. Epochs past the 32-bit
 * range (2136-02-07) are not rejected: the loop keeps counting years, so a
 * value that large is a caller bug, not a crash. `out == NULL` is ignored. */
void pm_time_from_epoch(uint32_t epoch, pm_datetime_t *out);

/* Validates and converts civil time. Returns PM_ERR_PARAM for an
 * out-of-range field (year 2000..2135, month 1..12, day valid for that month,
 * hour/minute/second in range). */
pm_err_t pm_time_to_epoch(const pm_datetime_t *dt, uint32_t *epoch);

#endif /* PM_TIME_H */
