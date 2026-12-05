#include "pm_port_stm32f1.h"
#include "pm_f1_interrupts.h"
#include "pm_rtc.h"
#include "pm_bkp.h"
#include <string.h>

/* --------------------------------------------------------------------- RTC */
#if defined(PM_ENABLE_RTC)

#define PM_F1_RTC_PRESCALER 32767u   /* 32.768 kHz / (32767 + 1) = 1 Hz */

static pm_err_t rtc_wait_rtoff(void)
{
    uint32_t spin = 0x100000u;

    while ((RTC->CRL & RTC_CRL_RTOFF) == 0u) {
        if (--spin == 0u) {
            return PM_ERR_TIMEOUT;
        }
    }
    return PM_OK;
}

static pm_err_t f1_rtc_open(void *ctx, pm_rtc_t *r, const pm_rtc_cfg_t *cfg,
                            bool *was_running)
{
    uint32_t bdcr;
    uint32_t spin;
    pm_err_t rc;

    PM_UNUSED(ctx);
    if ((r == NULL) || (cfg == NULL) || (was_running == NULL)) {
        return PM_ERR_NULL;
    }
    if (cfg->hw_id >= PM_F1_RTC_COUNT) {
        return PM_ERR_RANGE;
    }

    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_RCC_BKP_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess();

    bdcr = RCC->BDCR;
    if (((bdcr & RCC_BDCR_RTCEN) != 0u) &&
        ((bdcr & RCC_BDCR_RTCSEL) != RCC_BDCR_RTCSEL_0)) {
        /* The domain already counts from another source; changing it needs a
         * backup-domain reset, which would stop the running time. */
        return PM_ERR_CONFLICT;
    }
    *was_running = ((bdcr & RCC_BDCR_RTCEN) != 0u);

    if ((bdcr & RCC_BDCR_LSERDY) == 0u) {
        const uint32_t start = HAL_GetTick();

        RCC->BDCR |= RCC_BDCR_LSEON;
        while ((RCC->BDCR & RCC_BDCR_LSERDY) == 0u) {
            if ((uint32_t)(HAL_GetTick() - start) >= LSE_STARTUP_TIMEOUT) {
                return PM_ERR_IO;   /* 32.768 kHz crystal did not start */
            }
        }
    }

    if (!*was_running) {
        RCC->BDCR = (RCC->BDCR & ~RCC_BDCR_RTCSEL) | RCC_BDCR_RTCSEL_0;

        rc = rtc_wait_rtoff();
        if (rc != PM_OK) {
            return rc;
        }
        RTC->CRL |= RTC_CRL_CNF;
        RTC->PRLH = 0u;
        RTC->PRLL = (uint16_t)PM_F1_RTC_PRESCALER;
        RTC->CRL &= ~RTC_CRL_CNF;
        (void)rtc_wait_rtoff();
    }

    RCC->BDCR |= RCC_BDCR_RTCEN;

    /* APB-to-RTC shadow synchronization: clear RSF, wait until the counter
     * registers are readable. Without this the first CNT read can be stale. */
    RTC->CRL &= ~RTC_CRL_RSF;
    spin = 0x100000u;
    while (((RTC->CRL & RTC_CRL_RSF) == 0u) && (spin != 0u)) {
        spin--;
    }
    if ((RTC->CRL & RTC_CRL_RSF) == 0u) {
        return PM_ERR_TIMEOUT;
    }
    return PM_OK;
}

static void f1_rtc_close(void *ctx, pm_rtc_t *r)
{
    /* The counter is the point of an RTC: it keeps running across deinit. */
    PM_UNUSED(ctx);
    PM_UNUSED(r);
}

static pm_err_t f1_rtc_get_seconds(void *ctx, pm_rtc_t *r, uint32_t *seconds)
{
    uint32_t hi;
    uint32_t lo;
    uint32_t hi2;

    PM_UNUSED(ctx);
    if ((r == NULL) || (seconds == NULL)) {
        return PM_ERR_NULL;
    }

    do {
        hi  = RTC->CNTH;
        lo  = RTC->CNTL;
        hi2 = RTC->CNTH;
    } while (hi != hi2);

    *seconds = (hi << 16) | (lo & 0xFFFFu);
    return PM_OK;
}

static pm_err_t f1_rtc_set_seconds(void *ctx, pm_rtc_t *r, uint32_t seconds)
{
    pm_err_t rc;

    PM_UNUSED(ctx);
    if (r == NULL) {
        return PM_ERR_NULL;
    }
    if (seconds == 0u) {
        return PM_ERR_PARAM;
    }

    rc = rtc_wait_rtoff();
    if (rc != PM_OK) {
        return rc;
    }
    RTC->CRL |= RTC_CRL_CNF;
    RTC->CNTH = (uint16_t)(seconds >> 16);
    RTC->CNTL = (uint16_t)(seconds & 0xFFFFu);
    RTC->CRL &= ~RTC_CRL_CNF;
    return rtc_wait_rtoff();
}

const pm_rtc_ops_t pm_f1_rtc_ops = {
    .open        = f1_rtc_open,
    .close       = f1_rtc_close,
    .get_seconds = f1_rtc_get_seconds,
    .set_seconds = f1_rtc_set_seconds,
};

#endif /* PM_ENABLE_RTC */

/* --------------------------------------------------------------------- BKP */
#if defined(PM_ENABLE_BKP)

#define PM_F1_BKP_REGS  10u

static volatile uint32_t *bkp_reg(uint8_t index)
{
    switch (index) {
    case 0u: return &BKP->DR1;
    case 1u: return &BKP->DR2;
    case 2u: return &BKP->DR3;
    case 3u: return &BKP->DR4;
    case 4u: return &BKP->DR5;
    case 5u: return &BKP->DR6;
    case 6u: return &BKP->DR7;
    case 7u: return &BKP->DR8;
    case 8u: return &BKP->DR9;
    case 9u: return &BKP->DR10;
    default: return NULL;
    }
}

static pm_err_t f1_bkp_open(void *ctx, pm_bkp_t *b, const pm_bkp_cfg_t *cfg)
{
    PM_UNUSED(ctx);
    if ((b == NULL) || (cfg == NULL)) {
        return PM_ERR_NULL;
    }
    if (cfg->count > PM_F1_BKP_REGS) {
        return PM_ERR_PARAM;
    }

    __HAL_RCC_PWR_CLK_ENABLE();
    __HAL_RCC_BKP_CLK_ENABLE();
    HAL_PWR_EnableBkUpAccess();
    return PM_OK;
}

static void f1_bkp_close(void *ctx, pm_bkp_t *b)
{
    /* Values must survive; only the write protection could be restored, and
     * the RTC and BKP share it. Leave it open for the process lifetime. */
    PM_UNUSED(ctx);
    PM_UNUSED(b);
}

static pm_err_t f1_bkp_read(void *ctx, pm_bkp_t *b, uint8_t index,
                            uint16_t *value)
{
    volatile uint32_t *reg;

    PM_UNUSED(ctx);
    if ((b == NULL) || (value == NULL)) {
        return PM_ERR_NULL;
    }
    reg = bkp_reg(index);
    if (reg == NULL) {
        return PM_ERR_RANGE;
    }
    *value = (uint16_t)(*reg & 0xFFFFu);
    return PM_OK;
}

static pm_err_t f1_bkp_write(void *ctx, pm_bkp_t *b, uint8_t index,
                             uint16_t value)
{
    volatile uint32_t *reg;

    PM_UNUSED(ctx);
    if (b == NULL) {
        return PM_ERR_NULL;
    }
    reg = bkp_reg(index);
    if (reg == NULL) {
        return PM_ERR_RANGE;
    }
    *reg = (uint32_t)value;
    return PM_OK;
}

const pm_bkp_ops_t pm_f1_bkp_ops = {
    .open  = f1_bkp_open,
    .close = f1_bkp_close,
    .read  = f1_bkp_read,
    .write = f1_bkp_write,
};

#endif /* PM_ENABLE_BKP */
