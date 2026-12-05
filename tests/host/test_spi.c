#include "test_host.h"

#if defined(PM_ENABLE_SPI)
/* ------------------------------------------------------------------ spi */

static pm_spi_t s_spi;
static uint8_t  s_spi_tx[32];
static uint8_t  s_spi_rx[32];

static void make_spi_cfg(pm_spi_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->hw_id     = 1u;
    cfg->clock_hz  = 1000000u;
    cfg->mode      = PM_SPI_MODE_0;
    cfg->bit_order = PM_SPI_MSB_FIRST;
    cfg->nss       = PM_SPI_NSS_SOFT;
    cfg->use_dma   = false;
}

static void fill_spi_buffers(uint8_t len)
{
    uint8_t i;

    for (i = 0u; i < len; i++) {
        s_spi_tx[i] = (uint8_t)(0x10u + i);
        s_spi_rx[i] = 0u;
    }
}

static void test_spi_validation(void)
{
    pm_spi_cfg_t cfg;

    mock_reset();
    memset(&s_spi, 0, sizeof(s_spi));
    make_spi_cfg(&cfg);

    CHECK(pm_spi_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_spi_init(&s_spi, NULL) == PM_ERR_NULL);

    cfg.clock_hz = 0u;
    CHECK(pm_spi_init(&s_spi, &cfg) == PM_ERR_PARAM);

    make_spi_cfg(&cfg);
    cfg.mode = (pm_spi_mode_t)7;
    CHECK(pm_spi_init(&s_spi, &cfg) == PM_ERR_PARAM);

    make_spi_cfg(&cfg);
    cfg.bit_order = (pm_spi_bit_order_t)3;
    CHECK(pm_spi_init(&s_spi, &cfg) == PM_ERR_PARAM);

    make_spi_cfg(&cfg);
    cfg.hw_id = 9u;
    CHECK(pm_spi_init(&s_spi, &cfg) == PM_ERR_RANGE);

    make_spi_cfg(&cfg);
    cfg.use_dma = true;
    CHECK(pm_spi_init(&s_spi, &cfg) == PM_OK);
    CHECK(mock_spi_is_open(1u) == 1);
    CHECK(mock_spi_uses_dma(1u) == 1);
    CHECK(pm_spi_clock_hz(&s_spi) == 1000000u);

    CHECK(pm_spi_init(&s_spi, &cfg) == PM_ERR_BUSY);

    CHECK(pm_spi_deinit(&s_spi) == PM_OK);
    CHECK(mock_spi_is_open(1u) == 0);
    CHECK(pm_spi_clock_hz(&s_spi) == 0u);
    CHECK(pm_spi_deinit(&s_spi) == PM_OK);       /* idempotent */
}

static void test_spi_async(void)
{
    pm_spi_cfg_t cfg;
    pm_spi_stats_t stats;
    pm_evt_t evt;
    size_t done = 99u;

    mock_reset();
    memset(&s_spi, 0, sizeof(s_spi));
    host_time_reset();
    make_spi_cfg(&cfg);

    CHECK(pm_spi_init(&s_spi, &cfg) == PM_OK);

    fill_spi_buffers(3u);
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 3u, &done,
                          PM_SPI_TIMEOUT_NOW) == PM_ERR_AGAIN);
    CHECK(done == 0u);
    CHECK(mock_spi_capture_len(1u) == 3u);
    CHECK(memcmp(mock_spi_capture(1u), s_spi_tx, 3u) == 0);

    /* One transfer at a time. */
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 3u, &done,
                          PM_SPI_TIMEOUT_NOW) == PM_ERR_BUSY);

    /* Nothing is "received" until the ISR completes the transfer. */
    CHECK(s_spi_rx[0] == 0u);

    mock_spi_complete(1u);
    CHECK(memcmp(s_spi_rx, s_spi_tx, 3u) == 0);

    CHECK(pm_spi_poll(&s_spi, &evt, NULL, NULL) == true);
    CHECK(evt.id == PM_EVT_SPI_DONE);
    CHECK(evt.src == 1u);
    CHECK(evt.arg == 3u);
    CHECK(pm_spi_poll(&s_spi, &evt, NULL, NULL) == false);

    CHECK(pm_spi_get_stats(&s_spi, &stats) == PM_OK);
    CHECK(stats.transfers == 1u);
    CHECK(stats.tx_bytes == 3u);
    CHECK(stats.rx_bytes == 3u);
    CHECK(stats.errors == 0u);

    /* The instance is reusable after completion. */
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 2u, &done,
                          PM_SPI_TIMEOUT_NOW) == PM_ERR_AGAIN);
    mock_spi_complete(1u);
    CHECK(pm_spi_poll(&s_spi, &evt, NULL, NULL) == true);

    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 0u, &done,
                          PM_SPI_TIMEOUT_NOW) == PM_OK);
    CHECK(done == 0u);
    CHECK(pm_spi_transfer(&s_spi, NULL, s_spi_rx, 1u, &done, 0u) == PM_ERR_NULL);
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, NULL, 1u, &done, 0u) == PM_ERR_NULL);
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 70000u, &done, 0u) == PM_ERR_PARAM);

    CHECK(pm_spi_deinit(&s_spi) == PM_OK);
}

static void test_spi_sync(void)
{
    pm_spi_cfg_t cfg;
    size_t done = 0u;

    mock_reset();
    memset(&s_spi, 0, sizeof(s_spi));
    host_time_reset();
    make_spi_cfg(&cfg);

    CHECK(pm_spi_init(&s_spi, &cfg) == PM_OK);

    /* The mock completes inside start(), like a very fast interrupt. */
    mock_spi_set_auto_complete(1u, 1);
    fill_spi_buffers(4u);
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 4u, &done, 100u) == PM_OK);
    CHECK(done == 4u);
    CHECK(memcmp(s_spi_rx, s_spi_tx, 4u) == 0);

    CHECK(pm_spi_deinit(&s_spi) == PM_OK);
}

static void test_spi_timeout(void)
{
    pm_spi_cfg_t cfg;
    pm_spi_stats_t stats;
    size_t done = 0u;

    mock_reset();
    memset(&s_spi, 0, sizeof(s_spi));
    host_time_reset();
    make_spi_cfg(&cfg);

    CHECK(pm_spi_init(&s_spi, &cfg) == PM_OK);

    /* The mock never finishes; the model must abort and report progress. */
    mock_spi_set_progress(1u, 2u);
    fill_spi_buffers(8u);
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 8u, &done, 5u) == PM_ERR_TIMEOUT);
    CHECK(done == 2u);

    CHECK(pm_spi_get_stats(&s_spi, &stats) == PM_OK);
    CHECK(stats.aborted == 1u);
    CHECK(stats.transfers == 0u);

    /* The object must be usable again after a timeout. */
    mock_spi_set_auto_complete(1u, 1);
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 2u, &done, 100u) == PM_OK);
    CHECK(done == 2u);

    CHECK(pm_spi_deinit(&s_spi) == PM_OK);
}

static void test_spi_error(void)
{
    pm_spi_cfg_t cfg;
    pm_spi_stats_t stats;
    pm_evt_t evt;
    size_t done = 0u;

    mock_reset();
    memset(&s_spi, 0, sizeof(s_spi));
    host_time_reset();
    make_spi_cfg(&cfg);

    CHECK(pm_spi_init(&s_spi, &cfg) == PM_OK);

    mock_spi_set_fail(1u, 1);
    mock_spi_set_progress(1u, 1u);
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 4u, &done, 100u) == PM_ERR_IO);
    CHECK(done == 1u);

    CHECK(pm_spi_poll(&s_spi, &evt, NULL, NULL) == true);
    CHECK(evt.id == PM_EVT_SPI_ERROR);
    CHECK(evt.arg == 0x0008u);

    CHECK(pm_spi_get_stats(&s_spi, &stats) == PM_OK);
    CHECK(stats.errors == 1u);
    CHECK(stats.last_error == 0x0008u);

    /* Recovery: the next transfer runs normally. */
    mock_spi_set_fail(1u, 0);
    mock_spi_set_auto_complete(1u, 1);
    CHECK(pm_spi_transfer(&s_spi, s_spi_tx, s_spi_rx, 2u, &done, 100u) == PM_OK);
    CHECK(done == 2u);

    CHECK(pm_spi_deinit(&s_spi) == PM_OK);
}

#endif /* PM_ENABLE_SPI */

void test_host_spi(void)
{
#if defined(PM_ENABLE_SPI)
    test_spi_validation();
    test_spi_async();
    test_spi_sync();
    test_spi_timeout();
    test_spi_error();
#endif
}
