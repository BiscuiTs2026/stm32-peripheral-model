#include "test_host.h"

#if defined(PM_ENABLE_ADC)
/* ------------------------------------------------------------------ adc */

static pm_adc_t s_adc;

static void make_adc_cfg(pm_adc_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->hw_id       = 0u;
    cfg->channel     = 1u;
    cfg->sample_time = PM_ADC_SAMPLE_55CYCLES_5;
    cfg->vref_mv     = 3300u;
}

static void test_adc_validation(void)
{
    pm_adc_cfg_t cfg;
    uint16_t raw = 0u;

    mock_reset();
    memset(&s_adc, 0, sizeof(s_adc));
    make_adc_cfg(&cfg);

    CHECK(pm_adc_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_adc_init(&s_adc, NULL) == PM_ERR_NULL);

    make_adc_cfg(&cfg);
    cfg.vref_mv = 999u;
    CHECK(pm_adc_init(&s_adc, &cfg) == PM_ERR_PARAM);
    cfg.vref_mv = 5001u;
    CHECK(pm_adc_init(&s_adc, &cfg) == PM_ERR_PARAM);
    make_adc_cfg(&cfg);
    cfg.sample_time = (pm_adc_sample_t)99;
    CHECK(pm_adc_init(&s_adc, &cfg) == PM_ERR_PARAM);

    make_adc_cfg(&cfg);
    cfg.hw_id = 5u;
    CHECK(pm_adc_init(&s_adc, &cfg) == PM_ERR_RANGE);
    make_adc_cfg(&cfg);
    cfg.channel = 9u;
    CHECK(pm_adc_init(&s_adc, &cfg) == PM_ERR_RANGE);

    make_adc_cfg(&cfg);
    CHECK(pm_adc_init(&s_adc, &cfg) == PM_OK);
    CHECK(mock_adc_is_open(0u) == 1);
    CHECK(mock_adc_last_channel(0u) == 1);

    CHECK(pm_adc_init(&s_adc, &cfg) == PM_ERR_BUSY);

    CHECK(pm_adc_read(NULL, &raw, 0u) == PM_ERR_NULL);
    CHECK(pm_adc_read(&s_adc, NULL, 0u) == PM_ERR_NULL);

    CHECK(pm_adc_deinit(&s_adc) == PM_OK);
    CHECK(mock_adc_is_open(0u) == 0);
    CHECK(pm_adc_deinit(&s_adc) == PM_OK);       /* idempotent */

    CHECK(pm_adc_read(&s_adc, &raw, 0u) == PM_ERR_STATE);

    /* mV conversion is a pure function of the configured reference. */
    CHECK(pm_adc_to_mv(NULL, 4095u) == 3300u);
}

static void test_adc_async(void)
{
    pm_adc_cfg_t cfg;
    pm_adc_stats_t stats;
    pm_evt_t evt;
    uint16_t raw = 0u;
    uint16_t mv = 0u;

    mock_reset();
    memset(&s_adc, 0, sizeof(s_adc));
    make_adc_cfg(&cfg);

    CHECK(pm_adc_init(&s_adc, &cfg) == PM_OK);
    CHECK(pm_adc_to_mv(&s_adc, 2048u) == 1650u);
    CHECK(pm_adc_to_mv(&s_adc, 0u) == 0u);

    mock_adc_set_value(2048u);
    CHECK(pm_adc_read(&s_adc, &raw, PM_ADC_TIMEOUT_NOW) == PM_ERR_AGAIN);
    CHECK(pm_adc_read(&s_adc, &raw, PM_ADC_TIMEOUT_NOW) == PM_ERR_BUSY);

    mock_adc_complete();

    CHECK(pm_adc_poll(&s_adc, &evt, NULL, NULL) == true);
    CHECK(evt.id == PM_EVT_ADC_DONE);
    CHECK(evt.arg == 2048u);
    CHECK(pm_adc_poll(&s_adc, &evt, NULL, NULL) == false);

    CHECK(pm_adc_get_stats(&s_adc, &stats) == PM_OK);
    CHECK(stats.conversions == 1u);
    CHECK(stats.last_value == 2048u);

    /* Synchronous read through the automatic completion path. */
    mock_adc_set_auto_complete(1);
    mock_adc_set_value(4095u);
    CHECK(pm_adc_read(&s_adc, &raw, 100u) == PM_OK);
    CHECK(raw == 4095u);
    CHECK(pm_adc_read_mv(&s_adc, &mv, 100u) == PM_OK);
    CHECK(mv == 3300u);

    CHECK(pm_adc_get_stats(&s_adc, &stats) == PM_OK);
    CHECK(stats.conversions == 3u);

    CHECK(pm_adc_deinit(&s_adc) == PM_OK);
    CHECK(mock_adc_is_open(0u) == 0);
}

static void test_adc_timeout(void)
{
    pm_adc_cfg_t cfg;
    pm_adc_stats_t stats;
    uint16_t raw = 0u;

    mock_reset();
    memset(&s_adc, 0, sizeof(s_adc));
    make_adc_cfg(&cfg);

    CHECK(pm_adc_init(&s_adc, &cfg) == PM_OK);

    CHECK(pm_adc_read(&s_adc, &raw, 5u) == PM_ERR_TIMEOUT);

    CHECK(pm_adc_get_stats(&s_adc, &stats) == PM_OK);
    CHECK(stats.aborted == 1u);
    CHECK(stats.conversions == 0u);

    /* Usable again after the timeout. */
    mock_adc_set_auto_complete(1);
    mock_adc_set_value(1234u);
    CHECK(pm_adc_read(&s_adc, &raw, 100u) == PM_OK);
    CHECK(raw == 1234u);

    CHECK(pm_adc_deinit(&s_adc) == PM_OK);
}

static void test_adc_error(void)
{
    pm_adc_cfg_t cfg;
    pm_adc_stats_t stats;
    pm_evt_t evt;
    uint16_t raw = 0u;

    mock_reset();
    memset(&s_adc, 0, sizeof(s_adc));
    make_adc_cfg(&cfg);

    CHECK(pm_adc_init(&s_adc, &cfg) == PM_OK);

    mock_adc_set_fail(1);
    CHECK(pm_adc_read(&s_adc, &raw, 100u) == PM_ERR_IO);

    CHECK(pm_adc_poll(&s_adc, &evt, NULL, NULL) == true);
    CHECK(evt.id == PM_EVT_ADC_ERROR);
    CHECK(evt.arg == 0x0040u);

    CHECK(pm_adc_get_stats(&s_adc, &stats) == PM_OK);
    CHECK(stats.errors == 1u);
    CHECK(stats.last_error == 0x0040u);

    /* Recovery: the next conversion completes normally. */
    mock_adc_set_fail(0);
    mock_adc_set_auto_complete(1);
    mock_adc_set_value(77u);
    CHECK(pm_adc_read(&s_adc, &raw, 100u) == PM_OK);
    CHECK(raw == 77u);

    CHECK(pm_adc_deinit(&s_adc) == PM_OK);
}

#endif /* PM_ENABLE_ADC */

#if defined(PM_ENABLE_ADC_SCAN)
/* -------------------------------------------------------------- adc scan */

static pm_adc_scan_t s_scan;

static void make_scan_cfg(pm_adc_scan_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->hw_id       = 0u;
    cfg->count       = 2u;
    cfg->channels[0] = 4u;
    cfg->channels[1] = 5u;
    cfg->sample_time = PM_ADC_SAMPLE_55CYCLES_5;
    cfg->vref_mv     = 3300u;
}

static void test_adc_scan(void)
{
    pm_adc_scan_cfg_t cfg;
    uint16_t out[2];
    uint16_t values[2] = { 1000u, 2000u };

    mock_reset();
    memset(&s_scan, 0, sizeof(s_scan));
    make_scan_cfg(&cfg);

    CHECK(pm_adc_scan_init(&s_scan, &cfg) == PM_OK);
    CHECK(mock_adc_scan_is_open(0) == 1);
    CHECK(pm_adc_scan_read(&s_scan, out, 2u) == PM_ERR_AGAIN);
    CHECK(pm_adc_scan_read(&s_scan, out, 1u) == PM_ERR_PARAM);

    mock_adc_scan_set_values(values, 2u);
    mock_adc_scan_set_auto_complete(1);
    CHECK(pm_adc_scan_start(&s_scan) == PM_OK);
    CHECK(pm_adc_scan_read(&s_scan, out, 2u) == PM_OK);
    CHECK(out[0] == 1000u);
    CHECK(out[1] == 2000u);
    CHECK(pm_adc_scan_to_mv(&s_scan, out[0]) == 806u);
    CHECK(pm_adc_scan_deinit(&s_scan) == PM_OK);
    CHECK(mock_adc_scan_is_open(0) == 0);

    /* In-flight scan: a second start is refused until the ISR completes. */
    mock_reset();
    memset(&s_scan, 0, sizeof(s_scan));
    make_scan_cfg(&cfg);
    CHECK(pm_adc_scan_init(&s_scan, &cfg) == PM_OK);
    mock_adc_scan_set_auto_complete(0);
    CHECK(pm_adc_scan_start(&s_scan) == PM_OK);
    CHECK(pm_adc_scan_start(&s_scan) == PM_ERR_BUSY);
    CHECK(pm_adc_scan_read(&s_scan, out, 2u) == PM_ERR_AGAIN);
    mock_adc_scan_complete();
    CHECK(pm_adc_scan_read(&s_scan, out, 2u) == PM_OK);
    CHECK(pm_adc_scan_deinit(&s_scan) == PM_OK);

    /* DMA/ADC error path. */
    mock_reset();
    memset(&s_scan, 0, sizeof(s_scan));
    make_scan_cfg(&cfg);
    CHECK(pm_adc_scan_init(&s_scan, &cfg) == PM_OK);
    mock_adc_scan_set_fail(1);
    CHECK(pm_adc_scan_start(&s_scan) == PM_OK);
    CHECK(pm_adc_scan_read(&s_scan, out, 2u) == PM_ERR_IO);
    CHECK(pm_adc_scan_deinit(&s_scan) == PM_OK);

    /* Validation. */
    mock_reset();
    memset(&s_scan, 0, sizeof(s_scan));
    make_scan_cfg(&cfg);
    cfg.count = 0u;
    CHECK(pm_adc_scan_init(&s_scan, &cfg) == PM_ERR_PARAM);
}
#endif /* PM_ENABLE_ADC_SCAN */

void test_host_adc(void)
{
#if defined(PM_ENABLE_ADC)
    test_adc_validation();
    test_adc_async();
    test_adc_timeout();
    test_adc_error();
#endif
#if defined(PM_ENABLE_ADC_SCAN)
    test_adc_scan();
#endif
}
