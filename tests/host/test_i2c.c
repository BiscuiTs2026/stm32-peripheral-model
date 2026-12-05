#include "test_host.h"

#if defined(PM_ENABLE_I2C)
/* ------------------------------------------------------------------ i2c */

static pm_i2c_t s_i2c;
static uint8_t  s_i2c_wr[16];
static uint8_t  s_i2c_rd[16];

#define I2C_TEST_ADDR 0x38u   /* AHT20, 7-bit */

static void make_i2c_cfg(pm_i2c_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->hw_id    = 1u;
    cfg->clock_hz = 100000u;
}

static void test_i2c_validation(void)
{
    pm_i2c_cfg_t cfg;

    mock_reset();
    memset(&s_i2c, 0, sizeof(s_i2c));
    make_i2c_cfg(&cfg);

    CHECK(pm_i2c_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_i2c_init(&s_i2c, NULL) == PM_ERR_NULL);

    cfg.clock_hz = 9999u;
    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_ERR_PARAM);
    make_i2c_cfg(&cfg);
    cfg.clock_hz = 400001u;
    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_ERR_PARAM);

    make_i2c_cfg(&cfg);
    cfg.hw_id = 9u;
    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_ERR_RANGE);

    make_i2c_cfg(&cfg);
    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_OK);
    CHECK(mock_i2c_is_open(1u) == 1);
    CHECK(pm_i2c_clock_hz(&s_i2c) == 100000u);

    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_ERR_BUSY);

    /* Transfers reject bad arguments before touching the port. */
    CHECK(pm_i2c_write(NULL, I2C_TEST_ADDR, s_i2c_wr, 1u, NULL, 0u) == PM_ERR_NULL);
    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, NULL, 1u, NULL, 0u) == PM_ERR_NULL);
    CHECK(pm_i2c_write(&s_i2c, 0x80u, s_i2c_wr, 1u, NULL, 0u) == PM_ERR_PARAM);
    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 70000u, NULL, 0u) == PM_ERR_PARAM);
    CHECK(pm_i2c_read(&s_i2c, I2C_TEST_ADDR, NULL, 1u, NULL, 0u) == PM_ERR_NULL);
    CHECK(pm_i2c_write_read(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 0u, s_i2c_rd, 1u,
                            NULL, 0u) == PM_ERR_PARAM);

    CHECK(pm_i2c_deinit(&s_i2c) == PM_OK);
    CHECK(mock_i2c_is_open(1u) == 0);
    CHECK(pm_i2c_clock_hz(&s_i2c) == 0u);
    CHECK(pm_i2c_deinit(&s_i2c) == PM_OK);       /* idempotent */

    /* Not initialized -> state error, not a crash. */
    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 1u, NULL, 0u) == PM_ERR_STATE);
}

static void test_i2c_write_async(void)
{
    pm_i2c_cfg_t cfg;
    pm_i2c_stats_t stats;
    pm_evt_t evt;
    size_t done = 99u;

    mock_reset();
    memset(&s_i2c, 0, sizeof(s_i2c));
    host_time_reset();
    make_i2c_cfg(&cfg);

    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_OK);

    memset(s_i2c_wr, 0, sizeof(s_i2c_wr));
    s_i2c_wr[0] = 0xACu;
    s_i2c_wr[1] = 0x33u;

    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 2u, &done,
                       PM_I2C_TIMEOUT_NOW) == PM_ERR_AGAIN);
    CHECK(done == 0u);
    CHECK(mock_i2c_last_addr(1u) == (int)I2C_TEST_ADDR);
    CHECK(mock_i2c_capture_len(1u) == 2u);
    CHECK(memcmp(mock_i2c_capture(1u), s_i2c_wr, 2u) == 0);

    /* One transaction at a time. */
    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 2u, &done,
                       PM_I2C_TIMEOUT_NOW) == PM_ERR_BUSY);

    mock_i2c_complete(1u);

    CHECK(pm_i2c_poll(&s_i2c, &evt, NULL, NULL) == true);
    CHECK(evt.id == PM_EVT_I2C_DONE);
    CHECK(evt.src == 1u);
    CHECK(evt.arg == 2u);
    CHECK(pm_i2c_poll(&s_i2c, &evt, NULL, NULL) == false);

    CHECK(pm_i2c_get_stats(&s_i2c, &stats) == PM_OK);
    CHECK(stats.transfers == 1u);
    CHECK(stats.tx_bytes == 2u);
    CHECK(stats.rx_bytes == 0u);
    CHECK(stats.errors == 0u);

    CHECK(pm_i2c_deinit(&s_i2c) == PM_OK);
}

static void test_i2c_read_sync(void)
{
    pm_i2c_cfg_t cfg;
    pm_i2c_stats_t stats;
    size_t done = 0u;

    mock_reset();
    memset(&s_i2c, 0, sizeof(s_i2c));
    host_time_reset();
    make_i2c_cfg(&cfg);

    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_OK);

    memset(s_i2c_rd, 0, sizeof(s_i2c_rd));
    mock_i2c_set_auto_complete(1u, 1);
    CHECK(pm_i2c_read(&s_i2c, I2C_TEST_ADDR, s_i2c_rd, 3u, &done, 100u) == PM_OK);
    CHECK(done == 3u);
    CHECK(s_i2c_rd[0] == 0xC0u);
    CHECK(s_i2c_rd[1] == 0xC1u);
    CHECK(s_i2c_rd[2] == 0xC2u);

    CHECK(pm_i2c_get_stats(&s_i2c, &stats) == PM_OK);
    CHECK(stats.rx_bytes == 3u);

    CHECK(pm_i2c_deinit(&s_i2c) == PM_OK);
}

static void test_i2c_write_read(void)
{
    pm_i2c_cfg_t cfg;
    pm_i2c_stats_t stats;
    pm_evt_t evt;
    size_t done = 0u;

    mock_reset();
    memset(&s_i2c, 0, sizeof(s_i2c));
    host_time_reset();
    make_i2c_cfg(&cfg);

    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_OK);

    memset(s_i2c_rd, 0, sizeof(s_i2c_rd));
    s_i2c_wr[0] = 0x71u;                       /* AHT20 status register */

    CHECK(pm_i2c_write_read(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 1u, s_i2c_rd, 2u,
                            &done, PM_I2C_TIMEOUT_NOW) == PM_ERR_AGAIN);
    CHECK(mock_i2c_capture_len(1u) == 1u);
    CHECK(mock_i2c_capture(1u)[0] == 0x71u);

    mock_i2c_complete(1u);

    CHECK(pm_i2c_poll(&s_i2c, &evt, NULL, NULL) == true);
    CHECK(evt.id == PM_EVT_I2C_DONE);
    CHECK(evt.arg == 3u);                      /* 1 written + 2 read */

    CHECK(pm_i2c_get_stats(&s_i2c, &stats) == PM_OK);
    CHECK(stats.tx_bytes == 1u);
    CHECK(stats.rx_bytes == 2u);
    CHECK(s_i2c_rd[0] == 0xC0u);
    CHECK(s_i2c_rd[1] == 0xC1u);

    CHECK(pm_i2c_deinit(&s_i2c) == PM_OK);
}

static void test_i2c_timeout(void)
{
    pm_i2c_cfg_t cfg;
    pm_i2c_stats_t stats;
    size_t done = 0u;

    mock_reset();
    memset(&s_i2c, 0, sizeof(s_i2c));
    host_time_reset();
    make_i2c_cfg(&cfg);

    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_OK);

    /* The mock never completes; the model aborts and reports progress. */
    mock_i2c_set_progress(1u, 1u);
    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 8u, &done, 5u) == PM_ERR_TIMEOUT);
    CHECK(done == 1u);

    CHECK(pm_i2c_get_stats(&s_i2c, &stats) == PM_OK);
    CHECK(stats.aborted == 1u);
    CHECK(stats.transfers == 0u);

    /* Usable again after a timeout. */
    mock_i2c_set_auto_complete(1u, 1);
    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 2u, &done, 100u) == PM_OK);
    CHECK(done == 2u);

    CHECK(pm_i2c_deinit(&s_i2c) == PM_OK);
}

static void test_i2c_abort(void)
{
    pm_i2c_cfg_t cfg;
    pm_i2c_stats_t stats;
    pm_evt_t evt;
    size_t done = 9u;

    mock_reset();
    memset(&s_i2c, 0, sizeof(s_i2c));
    make_i2c_cfg(&cfg);

    CHECK(pm_i2c_abort(NULL, &done) == PM_ERR_NULL);
    CHECK(done == 0u);
    CHECK(pm_i2c_abort(&s_i2c, NULL) == PM_ERR_STATE);
    CHECK(pm_i2c_recover_bus(&s_i2c) == PM_ERR_STATE);
    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_OK);
    CHECK(pm_i2c_recover_bus(&s_i2c) == PM_ERR_DISABLED);

    mock_i2c_set_progress(cfg.hw_id, 1u);
    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 4u, &done,
                       PM_I2C_TIMEOUT_NOW) == PM_ERR_AGAIN);
    CHECK(pm_i2c_recover_bus(&s_i2c) == PM_ERR_BUSY);
    CHECK(pm_i2c_abort(&s_i2c, &done) == PM_OK);
    CHECK(done == 1u);

    pm_i2c_hw_done(&s_i2c, 4u, 0u);
    pm_i2c_hw_error(&s_i2c, PM_I2C_EERR_AF, 1u);
    CHECK(!pm_i2c_poll(&s_i2c, &evt, NULL, NULL));
    CHECK(pm_i2c_abort(&s_i2c, &done) == PM_OK);
    CHECK(done == 0u);
    CHECK(pm_i2c_get_stats(&s_i2c, &stats) == PM_OK);
    CHECK(stats.aborted == 1u);
    CHECK(stats.transfers == 0u);
    CHECK(stats.errors == 0u);

    mock_i2c_set_auto_complete(cfg.hw_id, 1);
    CHECK(pm_i2c_read(&s_i2c, I2C_TEST_ADDR, s_i2c_rd, 2u, &done,
                      PM_I2C_TIMEOUT_NOW) == PM_OK);
    CHECK(done == 2u);
    CHECK(pm_i2c_abort(&s_i2c, NULL) == PM_OK);
    CHECK(pm_i2c_poll(&s_i2c, &evt, NULL, NULL));
    CHECK(evt.id == PM_EVT_I2C_DONE);
    CHECK(pm_i2c_deinit(&s_i2c) == PM_OK);
}

static void test_i2c_error(void)
{
    pm_i2c_cfg_t cfg;
    pm_i2c_stats_t stats;
    pm_evt_t evt;
    size_t done = 0u;

    mock_reset();
    memset(&s_i2c, 0, sizeof(s_i2c));
    host_time_reset();
    make_i2c_cfg(&cfg);

    CHECK(pm_i2c_init(&s_i2c, &cfg) == PM_OK);

    mock_i2c_set_fail(1u, 1);
    mock_i2c_set_progress(1u, 1u);
    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 4u, &done, 100u) == PM_ERR_IO);
    CHECK(done == 1u);

    CHECK(pm_i2c_poll(&s_i2c, &evt, NULL, NULL) == true);
    CHECK(evt.id == PM_EVT_I2C_ERROR);
    CHECK(evt.arg == 0x0004u);

    CHECK(pm_i2c_get_stats(&s_i2c, &stats) == PM_OK);
    CHECK(stats.errors == 1u);
    CHECK(stats.last_error == 0x0004u);

    /* Recovery: a device that answers again works. */
    mock_i2c_set_fail(1u, 0);
    mock_i2c_set_auto_complete(1u, 1);
    CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 2u, &done, 100u) == PM_OK);
    CHECK(done == 2u);

    /* Optional classification: off by default, nothing moves. */
    {
        pm_i2c_err_counts_t ec;

        CHECK(pm_i2c_set_error_counting(NULL, true) == PM_ERR_NULL);
        CHECK(pm_i2c_get_error_counts(NULL, &ec) == PM_ERR_NULL);
        CHECK(pm_i2c_get_error_counts(&s_i2c, &ec) == PM_OK);
        CHECK((ec.af | ec.berr | ec.arlo | ec.ovr | ec.timeout | ec.other) == 0u);

        mock_i2c_set_auto_complete(1u, 0);
        mock_i2c_set_fail(1u, 1);
        mock_i2c_set_fail_mask(1u, PM_I2C_EERR_AF);
        CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 4u, &done, 100u) ==
              PM_ERR_IO);                        /* disabled: historical code */
        CHECK(pm_i2c_get_error_counts(&s_i2c, &ec) == PM_OK);
        CHECK(ec.af == 0u);                      /* disabled: no counting */

        /* Enabled: AF -> NACK, BERR/ARLO/LOCAL -> BUS, timeout counted. */
        CHECK(pm_i2c_set_error_counting(&s_i2c, true) == PM_OK);
        CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 4u, &done, 100u) ==
              PM_ERR_NACK);
        mock_i2c_set_fail_mask(1u, PM_I2C_EERR_BERR);
        CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 4u, &done, 100u) ==
              PM_ERR_BUS);
        mock_i2c_set_fail_mask(1u, PM_I2C_EERR_ARLO);
        CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 4u, &done, 100u) ==
              PM_ERR_BUS);
        mock_i2c_set_fail_mask(1u, PM_I2C_EERR_LOCAL);
        CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 4u, &done, 100u) ==
              PM_ERR_BUS);
        CHECK(pm_i2c_get_error_counts(&s_i2c, &ec) == PM_OK);
        CHECK(ec.af == 1u);
        CHECK(ec.berr == 1u);
        CHECK(ec.arlo == 1u);
        CHECK(ec.other == 1u);

        /* Deadline expiry counts as a timeout and keeps PM_ERR_TIMEOUT. */
        mock_i2c_set_fail(1u, 0);
        CHECK(pm_i2c_write(&s_i2c, I2C_TEST_ADDR, s_i2c_wr, 8u, &done, 5u) ==
              PM_ERR_TIMEOUT);
        CHECK(pm_i2c_get_error_counts(&s_i2c, &ec) == PM_OK);
        CHECK(ec.timeout == 1u);

        mock_i2c_set_auto_complete(1u, 1);
        CHECK(pm_i2c_set_error_counting(&s_i2c, false) == PM_OK);
    }

    CHECK(pm_i2c_deinit(&s_i2c) == PM_OK);
    {
        pm_i2c_err_counts_t ec;

        CHECK(pm_i2c_get_error_counts(&s_i2c, &ec) == PM_ERR_STATE);
        CHECK(pm_i2c_set_error_counting(&s_i2c, true) == PM_ERR_STATE);
    }
}

#endif /* PM_ENABLE_I2C */

void test_host_i2c(void)
{
#if defined(PM_ENABLE_I2C)
    test_i2c_validation();
    test_i2c_write_async();
    test_i2c_read_sync();
    test_i2c_write_read();
    test_i2c_timeout();
    test_i2c_abort();
    test_i2c_error();
#endif
}
