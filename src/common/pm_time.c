/*
 * pm_time.c - epoch <-> civil conversion (pure logic).
 */
#include "pm_time.h"

#define PM_TIME_SECONDS_PER_DAY 86400u
#define PM_TIME_MAX_YEAR        2135u

static const uint8_t s_days_in_month[12] = {
    31u, 28u, 31u, 30u, 31u, 30u, 31u, 31u, 30u, 31u, 30u, 31u
};

static bool is_leap(uint16_t year)
{
    if ((year % 4u) != 0u) {
        return false;
    }
    if ((year % 100u) != 0u) {
        return true;
    }
    return (year % 400u) == 0u;
}

uint8_t pm_time_days_in_month(uint16_t year, uint8_t month)
{
    if ((month == 0u) || (month > 12u)) {
        return 0u;
    }
    if ((month == 2u) && is_leap(year)) {
        return 29u;
    }
    return s_days_in_month[month - 1u];
}

void pm_time_from_epoch(uint32_t epoch, pm_datetime_t *out)
{
    uint32_t days;
    uint32_t secs;
    uint16_t year = PM_TIME_EPOCH_YEAR;
    uint8_t  month = 1u;
    uint8_t  dim;

    if (out == NULL) {
        return;
    }

    days = epoch / PM_TIME_SECONDS_PER_DAY;
    secs = epoch % PM_TIME_SECONDS_PER_DAY;

    for (;;) {
        uint16_t year_days = is_leap(year) ? 366u : 365u;

        if (days < year_days) {
            break;
        }
        days -= year_days;
        year++;
    }

    for (;;) {
        dim = pm_time_days_in_month(year, month);
        if (days < dim) {
            break;
        }
        days -= dim;
        month++;
    }

    out->year    = year;
    out->month   = month;
    out->day     = (uint8_t)(days + 1u);
    out->hour    = (uint8_t)(secs / 3600u);
    out->minute  = (uint8_t)((secs / 60u) % 60u);
    out->second  = (uint8_t)(secs % 60u);
    /* 2000-01-01 was a Saturday; weekday is Monday-based. */
    out->weekday = (uint8_t)(((epoch / PM_TIME_SECONDS_PER_DAY) + 5u) % 7u);
}

pm_err_t pm_time_to_epoch(const pm_datetime_t *dt, uint32_t *epoch)
{
    uint32_t days = 0u;
    uint16_t year;
    uint8_t  month;

    if ((dt == NULL) || (epoch == NULL)) {
        return PM_ERR_NULL;
    }
    if ((dt->year < PM_TIME_EPOCH_YEAR) || (dt->year > PM_TIME_MAX_YEAR)) {
        return PM_ERR_PARAM;
    }
    if ((dt->month == 0u) || (dt->month > 12u)) {
        return PM_ERR_PARAM;
    }
    if ((dt->day == 0u) ||
        (dt->day > pm_time_days_in_month(dt->year, dt->month))) {
        return PM_ERR_PARAM;
    }
    if ((dt->hour > 23u) || (dt->minute > 59u) || (dt->second > 59u)) {
        return PM_ERR_PARAM;
    }

    for (year = PM_TIME_EPOCH_YEAR; year < dt->year; year++) {
        days += is_leap(year) ? 366u : 365u;
    }
    for (month = 1u; month < dt->month; month++) {
        days += pm_time_days_in_month(dt->year, month);
    }
    days += (uint32_t)(dt->day - 1u);

    *epoch = (days * PM_TIME_SECONDS_PER_DAY)
           + ((uint32_t)dt->hour * 3600u)
           + ((uint32_t)dt->minute * 60u)
           + (uint32_t)dt->second;
    return PM_OK;
}
