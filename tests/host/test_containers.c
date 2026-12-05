#include "test_host.h"

/* --------------------------------------------------------------- ringbuf */

static void test_ringbuf(void)
{
    uint8_t storage[8];
    pm_ringbuf_t rb;
    uint8_t out[8];
    uint8_t src[16];

    CHECK(pm_rb_init(NULL, storage, 8) == PM_ERR_NULL);
    CHECK(pm_rb_init(&rb, NULL, 8) == PM_ERR_NULL);
    CHECK(pm_rb_init(&rb, storage, 3) == PM_ERR_PARAM);      /* not power of 2 */
    CHECK(pm_rb_init(&rb, storage, 0) == PM_ERR_PARAM);
    CHECK(pm_rb_init(&rb, storage, 8) == PM_OK);

    CHECK(pm_rb_free(&rb) == 7);                             /* one slot reserved */
    memset(src, 0xA5, sizeof(src));
    CHECK(pm_rb_write(&rb, src, 5) == 5);
    CHECK(pm_rb_used(&rb) == 5);
    CHECK(pm_rb_free(&rb) == 2);

    CHECK(pm_rb_write(&rb, src, 5) == 2);                    /* only 2 slots left */
    CHECK(pm_rb_dropped(&rb) == 3);

    CHECK(pm_rb_read(&rb, out, sizeof(out)) == 7);
    CHECK(out[0] == 0xA5);
    CHECK(pm_rb_used(&rb) == 0);
    CHECK(pm_rb_read(&rb, out, sizeof(out)) == 0);

    /* Wrap-around: write/read several times so head passes the end. */
    CHECK(pm_rb_write(&rb, src, 6) == 6);
    CHECK(pm_rb_read(&rb, out, 4) == 4);
    CHECK(pm_rb_write(&rb, src, 5) == 5);
    CHECK(pm_rb_read(&rb, out, 8) == 7);
    CHECK(pm_rb_used(&rb) == 0);

    /* consume() advances the tail without copying. */
    CHECK(pm_rb_write(&rb, src, 7) == 7);
    pm_rb_consume(&rb, 3);
    CHECK(pm_rb_used(&rb) == 4);
    pm_rb_consume(&rb, 100);                                 /* clamps */
    CHECK(pm_rb_used(&rb) == 0);
}

/* ----------------------------------------------------------------- evtq */

static void test_evtq(void)
{
    pm_evtq_t q;
    pm_evt_t e;

    pm_evtq_init(&q);

    pm_evtq_push(&q, PM_EVT_UART_RX_DATA, 1u, 0u);
    pm_evtq_push(&q, PM_EVT_UART_RX_DATA, 1u, 0u);           /* de-duplicated */
    CHECK(pm_evtq_pop(&q, &e) == true);
    CHECK(e.id == PM_EVT_UART_RX_DATA);
    CHECK(pm_evtq_pop(&q, &e) == false);

    pm_evtq_push(&q, PM_EVT_UART_RX_DATA, 1u, 0u);
    pm_evtq_push(&q, PM_EVT_UART_RX_DATA, 2u, 0u);           /* different src */
    CHECK(pm_evtq_pop(&q, &e) == true);
    CHECK(e.src == 1u);
    CHECK(pm_evtq_pop(&q, &e) == true);
    CHECK(e.src == 2u);

    /* Fill beyond depth: the newest is dropped and counted.
     * Capacity is PM_EVTQ_DEPTH-1 because one slot separates empty from full. */
    for (uint8_t i = 0u; i < PM_EVTQ_DEPTH + 4u; i++) {
        pm_evtq_push(&q, PM_EVT_UART_ERROR, i, 0u);
    }
    CHECK(pm_evtq_dropped(&q) == 5u);
    {
        uint8_t n = 0u;
        while (pm_evtq_pop(&q, &e)) {
            n++;
        }
        CHECK(n == PM_EVTQ_DEPTH - 1u);                      /* one slot reserved */
    }
}

/* ----------------------------------------------------------------- gpio */

static void test_gpio(void)
{
    pm_gpio_pin_t pin0;
    pm_gpio_pin_t bad;
    pm_gpio_level_t level;
    pm_gpio_cfg_t cfg;

    mock_reset();
    pin0.id = 0u;
    bad.id  = 99u;

    memset(&cfg, 0, sizeof(cfg));
    cfg.dir = PM_GPIO_DIR_OUT;
    cfg.initial_level = PM_GPIO_LEVEL_HIGH;

    CHECK(pm_gpio_configure(pin0, NULL) == PM_ERR_NULL);
    CHECK(pm_gpio_configure(bad, &cfg) == PM_ERR_RANGE);
    CHECK(pm_gpio_configure(pin0, &cfg) == PM_OK);
    CHECK(mock_gpio_is_configured(0u) == 1);
    CHECK(mock_gpio_level(0u) == PM_GPIO_LEVEL_HIGH);

    CHECK(pm_gpio_write(pin0, PM_GPIO_LEVEL_LOW) == PM_OK);
    CHECK(pm_gpio_read(pin0, &level) == PM_OK);
    CHECK(level == PM_GPIO_LEVEL_LOW);

    CHECK(pm_gpio_toggle(pin0) == PM_OK);
    CHECK(pm_gpio_read(pin0, &level) == PM_OK);
    CHECK(level == PM_GPIO_LEVEL_HIGH);

    CHECK(pm_gpio_read(pin0, NULL) == PM_ERR_NULL);
    CHECK(pm_gpio_read(bad, &level) == PM_ERR_RANGE);
    CHECK(level == PM_GPIO_LEVEL_LOW);      /* output defined on error */
}

void test_host_containers(void)
{
    test_ringbuf();
    test_evtq();
    test_gpio();
}
