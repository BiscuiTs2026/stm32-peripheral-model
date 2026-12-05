#include "test_host.h"

/* ------------------------------------------------------------------ time */

static void test_time(void)
{
    pm_datetime_t dt;
    uint32_t epoch = 0u;

    pm_time_from_epoch(0u, &dt);
    CHECK(dt.year == 2000u);
    CHECK(dt.month == 1u);
    CHECK(dt.day == 1u);
    CHECK(dt.hour == 0u);
    CHECK(dt.weekday == 5u);            /* 2000-01-01 was a Saturday */

    pm_time_from_epoch(86400u, &dt);
    CHECK((dt.year == 2000u) && (dt.month == 1u) && (dt.day == 2u));

    CHECK(pm_time_days_in_month(2024u, 2u) == 29u);
    CHECK(pm_time_days_in_month(2000u, 2u) == 29u);
    CHECK(pm_time_days_in_month(2100u, 2u) == 28u);   /* 100, not 400 */
    CHECK(pm_time_days_in_month(2026u, 13u) == 0u);

    dt.year = 2026u;
    dt.month = 12u;
    dt.day = 1u;
    dt.hour = 12u;
    dt.minute = 34u;
    dt.second = 56u;
    dt.weekday = 0u;
    CHECK(pm_time_to_epoch(&dt, &epoch) == PM_OK);
    {
        pm_datetime_t back;

        pm_time_from_epoch(epoch, &back);
        CHECK((back.year == 2026u) && (back.month == 12u) && (back.day == 1u));
        CHECK((back.hour == 12u) && (back.minute == 34u) && (back.second == 56u));
        CHECK(back.weekday == 1u);      /* 2026-12-01 was a Tuesday */
    }

    dt.year = 2023u;
    dt.month = 2u;
    dt.day = 29u;
    CHECK(pm_time_to_epoch(&dt, &epoch) == PM_ERR_PARAM);
    dt.year = 2024u;
    CHECK(pm_time_to_epoch(&dt, &epoch) == PM_OK);
    dt.year = 1999u;
    CHECK(pm_time_to_epoch(&dt, &epoch) == PM_ERR_PARAM);
    dt.year = 2026u;
    dt.month = 1u;
    dt.day = 1u;
    dt.hour = 24u;
    CHECK(pm_time_to_epoch(&dt, &epoch) == PM_ERR_PARAM);
    dt.hour = 0u;
    CHECK(pm_time_to_epoch(&dt, &epoch) == PM_OK);
    CHECK(pm_time_to_epoch(NULL, &epoch) == PM_ERR_NULL);
    CHECK(pm_time_to_epoch(&dt, NULL) == PM_ERR_NULL);
}

/* ------------------------------------------------------------------- rtc */

static void test_rtc(void)
{
#if defined(PM_ENABLE_RTC)
    pm_rtc_t rtc;
    pm_rtc_cfg_t cfg;
    uint32_t now = 0u;
    const uint32_t fallback = 86400u * 365u;   /* 2001-01-01 */

    mock_reset();
    (void)memset(&rtc, 0, sizeof(rtc));
    cfg.hw_id = 0u;
    cfg.fallback_epoch = fallback;

    CHECK(pm_rtc_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_rtc_init(&rtc, NULL) == PM_ERR_NULL);
    cfg.fallback_epoch = 0u;
    CHECK(pm_rtc_init(&rtc, &cfg) == PM_ERR_PARAM);
    cfg.fallback_epoch = fallback;
    cfg.hw_id = 9u;
    CHECK(pm_rtc_init(&rtc, &cfg) == PM_ERR_RANGE);
    cfg.hw_id = 0u;

    /* Cold domain: the core seeds the fallback epoch. */
    CHECK(pm_rtc_init(&rtc, &cfg) == PM_OK);
    CHECK(pm_rtc_is_ready(&rtc) == true);
    CHECK(mock_rtc_is_open(0u) == 1);
    CHECK(mock_rtc_seconds(0u) == fallback);
    CHECK(pm_rtc_now(&rtc, &now) == PM_OK);
    CHECK(now == fallback);
    mock_rtc_advance(0u, 7u);
    CHECK(pm_rtc_now(&rtc, &now) == PM_OK);
    CHECK(now == (fallback + 7u));

    CHECK(pm_rtc_init(&rtc, &cfg) == PM_ERR_BUSY);
    CHECK(pm_rtc_set(&rtc, 0u) == PM_ERR_PARAM);
    CHECK(pm_rtc_set(&rtc, 123456u) == PM_OK);
    CHECK(pm_rtc_now(&rtc, &now) == PM_OK);
    CHECK(now == 123456u);

    /* Warm domain: the stored counter wins over the fallback. */
    CHECK(pm_rtc_deinit(&rtc) == PM_OK);
    CHECK(pm_rtc_is_ready(&rtc) == false);
    CHECK(pm_rtc_now(&rtc, &now) == PM_ERR_STATE);
    mock_rtc_set_running(0u, 1);
    CHECK(pm_rtc_init(&rtc, &cfg) == PM_OK);
    CHECK(pm_rtc_now(&rtc, &now) == PM_OK);
    CHECK(now == 123456u);
    CHECK(pm_rtc_deinit(&rtc) == PM_OK);
#else
    mock_reset();
#endif
}

/* ------------------------------------------------------------------- bkp */

static void test_bkp(void)
{
#if defined(PM_ENABLE_BKP)
    pm_bkp_t bkp;
    pm_bkp_cfg_t cfg;
    uint16_t v = 0u;

    mock_reset();
    (void)memset(&bkp, 0, sizeof(bkp));
    cfg.hw_id = 0u;
    cfg.count = 10u;

    CHECK(pm_bkp_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_bkp_init(&bkp, NULL) == PM_ERR_NULL);
    cfg.count = 0u;
    CHECK(pm_bkp_init(&bkp, &cfg) == PM_ERR_PARAM);
    cfg.count = 11u;
    CHECK(pm_bkp_init(&bkp, &cfg) == PM_ERR_PARAM);   /* port has 10 regs */
    cfg.count = 10u;
    cfg.hw_id = 9u;
    CHECK(pm_bkp_init(&bkp, &cfg) == PM_ERR_RANGE);
    cfg.hw_id = 0u;

    CHECK(pm_bkp_init(&bkp, &cfg) == PM_OK);
    CHECK(pm_bkp_count(&bkp) == 10u);
    CHECK(mock_bkp_is_open(0u) == 1);
    CHECK(pm_bkp_read(&bkp, 0u, &v) == PM_OK);
    CHECK(v == 0u);

    CHECK(pm_bkp_write(&bkp, 0u, 0xBEEFu) == PM_OK);
    CHECK(pm_bkp_read(&bkp, 0u, &v) == PM_OK);
    CHECK(v == 0xBEEFu);
    CHECK(mock_bkp_value(0u, 0u) == 0xBEEFu);
    CHECK(pm_bkp_write(&bkp, 10u, 1u) == PM_ERR_RANGE);
    CHECK(pm_bkp_read(&bkp, 10u, &v) == PM_ERR_RANGE);
    CHECK(pm_bkp_read(&bkp, 0u, NULL) == PM_ERR_NULL);

    CHECK(pm_bkp_init(&bkp, &cfg) == PM_ERR_BUSY);
    CHECK(pm_bkp_deinit(&bkp) == PM_OK);
    CHECK(pm_bkp_count(&bkp) == 0u);
    CHECK(pm_bkp_read(&bkp, 0u, &v) == PM_ERR_STATE);
    CHECK(mock_bkp_value(0u, 0u) == 0xBEEFu);   /* values survive deinit */
#else
    mock_reset();
#endif
}

void test_host_time(void)
{
    test_time();
    test_rtc();
    test_bkp();
}
