#include "test_host.h"

/* ----------------------------------------------------------------- uart */

static pm_uart_t s_uart;
static uint8_t   s_rx[64];
static uint8_t   s_tx[64];

static void make_cfg(pm_uart_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->hw_id      = 1u;
    cfg->baudrate   = 115200u;
    cfg->parity     = PM_UART_PARITY_NONE;
    cfg->stop_bits  = PM_UART_STOP_1;
    cfg->data_bits  = 8u;
    cfg->rx_storage = s_rx;
    cfg->rx_size    = (uint16_t)sizeof(s_rx);
    cfg->tx_storage = s_tx;
    cfg->tx_size    = (uint16_t)sizeof(s_tx);
}

static int s_cb_count;
static pm_evt_id_t s_last_evt;

static void on_event(pm_uart_t *u, const pm_evt_t *evt, void *ctx)
{
    (void)u;
    (void)ctx;
    s_cb_count++;
    s_last_evt = evt->id;
}

static void test_uart_validation(void)
{
    pm_uart_cfg_t cfg;

    mock_reset();
    memset(&s_uart, 0, sizeof(s_uart));
    make_cfg(&cfg);

    CHECK(pm_uart_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_uart_init(&s_uart, NULL) == PM_ERR_NULL);

    cfg.baudrate = 0u;
    CHECK(pm_uart_init(&s_uart, &cfg) == PM_ERR_PARAM);

    make_cfg(&cfg);
    cfg.data_bits = 9u;
    CHECK(pm_uart_init(&s_uart, &cfg) == PM_ERR_PARAM);

    make_cfg(&cfg);
    cfg.rx_size = 48u;                       /* not a power of two */
    CHECK(pm_uart_init(&s_uart, &cfg) == PM_ERR_PARAM);

    make_cfg(&cfg);
    cfg.hw_id = 9u;
    CHECK(pm_uart_init(&s_uart, &cfg) == PM_ERR_RANGE);

    make_cfg(&cfg);
    CHECK(pm_uart_init(&s_uart, &cfg) == PM_OK);
    CHECK(mock_uart_is_open(1u) == 1);

    /* A second init on the same hardware instance is a lifecycle error. */
    CHECK(pm_uart_init(&s_uart, &cfg) == PM_ERR_BUSY);

    CHECK(pm_uart_deinit(&s_uart) == PM_OK);
    CHECK(mock_uart_is_open(1u) == 0);
    CHECK(pm_uart_deinit(&s_uart) == PM_OK);     /* idempotent */
}

static void test_uart_tx(void)
{
    pm_uart_cfg_t cfg;
    pm_uart_stats_t stats;
    pm_evt_t evt;
    size_t written = 0u;
    static const uint8_t msg[] = "hello";

    mock_reset();
    memset(&s_uart, 0, sizeof(s_uart));
    host_time_reset();
    s_cb_count = 0;
    make_cfg(&cfg);

    CHECK(pm_uart_init(&s_uart, &cfg) == PM_OK);
    CHECK(pm_uart_write(&s_uart, msg, sizeof(msg) - 1u, &written,
                        PM_UART_TIMEOUT_NOW) == PM_OK);
    CHECK(written == 5u);
    CHECK(mock_uart_tx_len() == 5u);
    CHECK(memcmp(mock_uart_tx_data(), "hello", 5u) == 0);

    /* Nothing is consumed from the ring until the TX interrupt fires. */
    CHECK(pm_uart_get_stats(&s_uart, &stats) == PM_OK);
    CHECK(stats.tx_bytes == 0u);

    pm_uart_hw_tx_complete(&s_uart);
    CHECK(pm_uart_get_stats(&s_uart, &stats) == PM_OK);
    CHECK(stats.tx_bytes == 5u);

    CHECK(pm_uart_poll(&s_uart, &evt, NULL, NULL) == true);
    CHECK(evt.id == PM_EVT_UART_TX_DONE);
    CHECK(pm_uart_poll(&s_uart, &evt, NULL, NULL) == false);

    /* Callback path: runs on poll, never in the "ISR". */
    (void)pm_uart_write(&s_uart, msg, 1u, NULL, PM_UART_TIMEOUT_NOW);
    pm_uart_hw_tx_complete(&s_uart);
    CHECK(s_cb_count == 0);
    CHECK(pm_uart_poll(&s_uart, NULL, on_event, NULL) == true);
    CHECK(s_cb_count == 1);
    CHECK(s_last_evt == PM_EVT_UART_TX_DONE);
}

PM_UART_DEF(s_easy_uart, 32, 64);
static unsigned s_pending;
static unsigned s_uart_events;

static void on_easy_uart(pm_uart_t *uart, const pm_evt_t *event, void *context)
{
    CHECK(uart == &s_easy_uart && context == &s_uart_events);
    CHECK(event->id == PM_EVT_UART_RX_DATA);
    ++s_uart_events;
}

static bool busy_source(void)
{
    if (s_pending == 0u) {
        return false;
    }
    --s_pending;
    return true;
}

PM_UART_SERVICE_DEF(s_easy_uart, on_easy_uart, &s_uart_events)
PM_SYSTEM_DEFINE(busy_source, PM_SERVICE(s_easy_uart));

static void test_pm_easy(void)
{
    unsigned dispatched = 0u;
    size_t received = 0u;
    uint8_t byte = 0u;

    mock_reset();
    CHECK(PM_UART_INIT(s_easy_uart, 1u, 115200u) == PM_OK);
    pm_uart_hw_rx_byte(&s_easy_uart, 'X');
    s_pending = PM_EVTQ_DEPTH + 3u;

    CHECK(pm_system_poll(1u, &dispatched) && dispatched == 1u && s_uart_events == 0u);
    CHECK(pm_system_poll(1u, &dispatched) && dispatched == 1u && s_uart_events == 1u);
    CHECK(pm_uart_read(&s_easy_uart, &byte, 1u, &received) == PM_OK && received == 1u && byte == 'X');
    CHECK(pm_system_poll(0u, &dispatched) && dispatched == PM_EVTQ_DEPTH && s_pending == 2u);
    CHECK(!pm_system_poll(0u, &dispatched) && dispatched == 2u && s_pending == 0u);
    CHECK(!pm_system_poll(0u, NULL));
    CHECK(pm_uart_deinit(&s_easy_uart) == PM_OK);
}

static void test_uart_rx(void)
{
    pm_uart_cfg_t cfg;
    pm_uart_stats_t stats;
    pm_evt_t evt;
    uint8_t buf[8];
    size_t got = 0u;

    mock_reset();
    memset(&s_uart, 0, sizeof(s_uart));
    make_cfg(&cfg);
    CHECK(pm_uart_init(&s_uart, &cfg) == PM_OK);

    CHECK(pm_uart_read(&s_uart, buf, sizeof(buf), &got) == PM_ERR_AGAIN);
    CHECK(got == 0u);

    pm_uart_hw_rx_byte(&s_uart, 'A');      /* pretending to be the RX ISR */
    pm_uart_hw_rx_byte(&s_uart, 'B');

    CHECK(pm_uart_poll(&s_uart, &evt, NULL, NULL) == true);
    CHECK(evt.id == PM_EVT_UART_RX_DATA);
    CHECK(pm_uart_poll(&s_uart, &evt, NULL, NULL) == false);   /* de-duplicated */

    CHECK(pm_uart_read(&s_uart, buf, sizeof(buf), &got) == PM_OK);
    CHECK(got == 2u);
    CHECK(buf[0] == 'A');
    CHECK(buf[1] == 'B');

    CHECK(pm_uart_get_stats(&s_uart, &stats) == PM_OK);
    CHECK(stats.rx_bytes == 2u);
    CHECK(stats.rx_dropped == 0u);

    CHECK(pm_uart_flush_rx(&s_uart) == PM_OK);
    CHECK(pm_uart_read(&s_uart, buf, sizeof(buf), &got) == PM_ERR_AGAIN);
}

static void test_uart_timeout(void)
{
    pm_uart_cfg_t cfg;
    pm_uart_stats_t stats;
    uint8_t big[200];
    size_t written = 0u;

    memset(big, 0x5A, sizeof(big));
    mock_reset();
    memset(&s_uart, 0, sizeof(s_uart));
    host_time_reset();
    make_cfg(&cfg);

    CHECK(pm_uart_init(&s_uart, &cfg) == PM_OK);

    /* Ring capacity is 63 bytes after reserving one slot. */
    CHECK(pm_uart_write(&s_uart, big, sizeof(big), &written,
                        PM_UART_TIMEOUT_NOW) == PM_ERR_AGAIN);
    CHECK(written == 63u);

    CHECK(pm_uart_get_stats(&s_uart, &stats) == PM_OK);
    CHECK(stats.tx_dropped == 200u - 63u);

    /* Blocking form: the mock never completes TX, so it must time out. */
    CHECK(pm_uart_write(&s_uart, big, sizeof(big), &written, 20u) == PM_ERR_TIMEOUT);
    CHECK(written == 0u);
}

void test_host_uart(void)
{
    test_uart_validation();
    test_uart_tx();
    test_uart_rx();
    test_pm_easy();
    test_uart_timeout();
}
