#include "test_host.h"

#if defined(PM_ENABLE_PWM)
/* ------------------------------------------------------------------ pwm */

static pm_pwm_t s_pwm;

static void make_pwm_cfg(pm_pwm_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->hw_id         = 2u;      /* arbitrary valid channel */
    cfg->freq_hz       = 2000u;
    cfg->duty_permille = 200u;    /* 20 % */
}

static void test_pwm_validation(void)
{
    pm_pwm_cfg_t cfg;

    mock_reset();
    memset(&s_pwm, 0, sizeof(s_pwm));
    make_pwm_cfg(&cfg);

    CHECK(pm_pwm_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_pwm_init(&s_pwm, NULL) == PM_ERR_NULL);

    make_pwm_cfg(&cfg);
    cfg.freq_hz = 0u;
    CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_ERR_PARAM);
    make_pwm_cfg(&cfg);
    cfg.freq_hz = PM_PWM_FREQ_MAX + 1u;
    CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_ERR_PARAM);
    make_pwm_cfg(&cfg);
    cfg.duty_permille = 1001u;
    CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_ERR_PARAM);
    make_pwm_cfg(&cfg);
    cfg.hw_id = MOCK_PWM_COUNT;
    CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_ERR_RANGE);

    /* BOARD_PWM_BUZZER was removed: PB9 has no PWM channel, so the old id 3
     * must be rejected even though it used to be the top channel. */
    make_pwm_cfg(&cfg);
    cfg.hw_id = 3u;
    CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_ERR_RANGE);

    make_pwm_cfg(&cfg);
    CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_OK);
    CHECK(mock_pwm_is_open(2u) == 1);
    CHECK(mock_pwm_frequency(2u) == 2000u);
    CHECK(mock_pwm_duty(2u) == 200u);
    CHECK(mock_pwm_is_enabled(2u) == 1);
    CHECK(pm_pwm_frequency_hz(&s_pwm) == 2000u);
    CHECK(pm_pwm_duty_permille(&s_pwm) == 200u);

    CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_ERR_BUSY);

    CHECK(pm_pwm_deinit(&s_pwm) == PM_OK);
    CHECK(mock_pwm_is_open(2u) == 0);
    CHECK(pm_pwm_frequency_hz(&s_pwm) == 0u);
    CHECK(pm_pwm_duty_permille(&s_pwm) == 0u);
    CHECK(pm_pwm_deinit(&s_pwm) == PM_OK);       /* idempotent */

    CHECK(pm_pwm_set_duty(&s_pwm, 100u) == PM_ERR_STATE);
    CHECK(pm_pwm_set_frequency(&s_pwm, 1000u, NULL) == PM_ERR_STATE);
    CHECK(pm_pwm_set_pulse_us(&s_pwm, 1500u) == PM_ERR_STATE);
    CHECK(pm_pwm_enable(&s_pwm, true) == PM_ERR_STATE);

#if defined(PM_ENABLE_TONE)
    /* One pin belongs to one backend, checked from both sides. */
    {
        pm_tone_t    tone;
        pm_tone_cfg_t tcfg;

        mock_reset();
        memset(&s_pwm, 0, sizeof(s_pwm));
        memset(&tone, 0, sizeof(tone));
        tcfg.hw_id         = 0u;
        tcfg.freq_hz       = 2000u;
        tcfg.duty_permille = 50u;

        mock_pwm_share_tone_pin(1u);
        CHECK(pm_tone_init(&tone, &tcfg) == PM_OK);
        make_pwm_cfg(&cfg);
        cfg.hw_id = 1u;                        /* shares the tone pin */
        CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_ERR_CONFLICT);
        CHECK(pm_tone_deinit(&tone) == PM_OK);

        /* Reverse order: PWM first, then the tone on the same pin. */
        CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_OK);
        memset(&tone, 0, sizeof(tone));
        CHECK(pm_tone_init(&tone, &tcfg) == PM_ERR_CONFLICT);
        CHECK(pm_pwm_deinit(&s_pwm) == PM_OK);
        mock_pwm_share_tone_pin(0xFFu);
    }
#endif
}

static void test_pwm_ops(void)
{
    pm_pwm_cfg_t cfg;
    uint32_t actual = 0u;

    mock_reset();
    memset(&s_pwm, 0, sizeof(s_pwm));
    make_pwm_cfg(&cfg);
    cfg.hw_id   = 2u;             /* servo */
    cfg.freq_hz = 50u;
    cfg.duty_permille = 75u;      /* 1.5 ms */

    CHECK(pm_pwm_init(&s_pwm, &cfg) == PM_OK);
    CHECK(pm_pwm_frequency_hz(&s_pwm) == 50u);
    CHECK(pm_pwm_duty_permille(&s_pwm) == 75u);

    CHECK(pm_pwm_set_duty(&s_pwm, 250u) == PM_OK);
    CHECK(mock_pwm_duty(2u) == 250u);
    CHECK(pm_pwm_duty_permille(&s_pwm) == 250u);
    CHECK(pm_pwm_set_duty(&s_pwm, 1001u) == PM_ERR_PARAM);

    CHECK(pm_pwm_set_frequency(&s_pwm, 100u, &actual) == PM_OK);
    CHECK(actual == 100u);
    CHECK(pm_pwm_frequency_hz(&s_pwm) == 100u);
    CHECK(mock_pwm_frequency(2u) == 100u);
    CHECK(pm_pwm_set_frequency(&s_pwm, 0u, &actual) == PM_ERR_PARAM);

    /* 1500 us at 100 Hz = 15 % = 150 permille. */
    CHECK(pm_pwm_set_pulse_us(&s_pwm, 1500u) == PM_OK);
    CHECK(pm_pwm_duty_permille(&s_pwm) == 150u);

    /* Longer than the period clamps to 1000. */
    CHECK(pm_pwm_set_pulse_us(&s_pwm, 20000u) == PM_OK);
    CHECK(pm_pwm_duty_permille(&s_pwm) == 1000u);

    CHECK(pm_pwm_enable(&s_pwm, false) == PM_OK);
    CHECK(mock_pwm_is_enabled(2u) == 0);
    CHECK(pm_pwm_enable(&s_pwm, true) == PM_OK);
    CHECK(mock_pwm_is_enabled(2u) == 1);

    CHECK(pm_pwm_deinit(&s_pwm) == PM_OK);
}

static void test_pwm_math(void)
{
    pm_pwm_timing_t t;

    CHECK(pm_pwm_timing_compute(72000000u, 1000u, NULL) == PM_ERR_NULL);
    CHECK(pm_pwm_timing_compute(0u, 1000u, &t) == PM_ERR_PARAM);
    CHECK(pm_pwm_timing_compute(72000000u, 0u, &t) == PM_ERR_PARAM);

    /* 50 Hz on 72 MHz: PSC 21 / ARR 65453, i.e. 22 * 65454 ticks. */
    CHECK(pm_pwm_timing_compute(72000000u, 50u, &t) == PM_OK);
    CHECK(t.psc == 21u);
    CHECK(t.arr == 65453u);
    CHECK(t.actual_hz == 50u);

    CHECK(pm_pwm_timing_compute(72000000u, 2000u, &t) == PM_OK);
    CHECK(t.psc == 0u);
    CHECK(t.arr == 35999u);
    CHECK(t.actual_hz == 2000u);

    CHECK(pm_pwm_timing_compute(72000000u, 1000000u, &t) == PM_OK);
    CHECK(t.psc == 0u);
    CHECK(t.arr == 71u);

    /* 100 Hz clock cannot produce 1 kHz: the self-check must refuse. */
    CHECK(pm_pwm_timing_compute(100u, 1000u, &t) == PM_ERR_PARAM);

    /* The board bug: PSC 0 + the servo ARR 19999 is 3.6 kHz, not 50 Hz.
       PSC 71 + ARR 19999 is the verified 50 Hz servo frame. */
    CHECK(pm_pwm_timing_matches(72000000u, 0u, 19999u, 50u, 10u) == false);
    CHECK(pm_pwm_timing_matches(72000000u, 71u, 19999u, 50u, 10u) == true);
    CHECK(pm_pwm_timing_matches(72000000u, 0u, 19999u, 3600u, 10u) == true);

    /* Boundary: each pair rounds to the requested integer frequency but is
     * not exact, so tolerance 0 must reject and 1 permille must accept.
     * (Round-first comparisons used to accept these at tolerance 0.) */
    CHECK(pm_pwm_timing_matches(72000000u, 407u, 391u, 450u, 0u) == false); /* 450.18 Hz */
    CHECK(pm_pwm_timing_matches(72000000u, 407u, 391u, 450u, 1u) == true);
    CHECK(pm_pwm_timing_matches(72000000u, 409u, 389u, 450u, 0u) == false); /* 450.28 Hz */
    CHECK(pm_pwm_timing_matches(72000000u, 409u, 389u, 450u, 1u) == true);
    CHECK(pm_pwm_timing_matches(72000000u, 389u, 368u, 500u, 0u) == false); /* 500.31 Hz */
    CHECK(pm_pwm_timing_matches(72000000u, 389u, 368u, 500u, 1u) == true);
    CHECK(pm_pwm_timing_matches(72000000u, 401u, 357u, 500u, 0u) == false); /* 500.29 Hz */
    CHECK(pm_pwm_timing_matches(72000000u, 401u, 357u, 500u, 1u) == true);

    CHECK(pm_pwm_compare_count(19999u, 75u) == 1500u);
    CHECK(pm_pwm_compare_count(19999u, 0u) == 0u);
    CHECK(pm_pwm_compare_count(19999u, 1000u) == 20000u);
    CHECK(pm_pwm_compare_count(65535u, 1000u) == 65535u);
}

#endif /* PM_ENABLE_PWM */

/* ------------------------------------------------------- timer arbitration */

static uint32_t s_probe_busy_id;
static int      s_probe_calls;

static bool timer_probe(void *ctx, uint8_t hw_id)
{
    PM_UNUSED(ctx);
    s_probe_calls++;
    return hw_id == (uint8_t)s_probe_busy_id;
}

static void test_timer_arbiter(void)
{
    pm_timer_claim_t pwm0;
    pm_timer_claim_t pwm1;
    pm_timer_claim_t other;

    pm_timer_reset();
    CHECK(pm_timer_claims(2u) == 0u);

    pwm0.hw_id    = 2u;             /* board numbering: 2 = TIM2 */
    pwm0.owner_id = 0u;
    pwm0.role     = PM_TIMER_ROLE_PWM;
    pwm0.psc      = 21u;
    pwm0.arr      = 65453u;
    pwm0.channels = 0x01u;

    CHECK(pm_timer_check(&pwm0) == PM_OK);
    CHECK(pm_timer_claim(&pwm0) == PM_OK);
    CHECK(pm_timer_claims(2u) == 1u);
    CHECK(pm_timer_claim(&pwm0) == PM_OK);          /* identical re-claim */
    CHECK(pm_timer_claims(2u) == 1u);

    /* Same period, different channel: allowed. */
    pwm1 = pwm0;
    pwm1.owner_id = 1u;
    pwm1.channels = 0x02u;
    CHECK(pm_timer_claim(&pwm1) == PM_OK);
    CHECK(pm_timer_claims(2u) == 2u);

    /* Same channel: conflict. */
    other = pwm1;
    other.channels = 0x01u;
    CHECK(pm_timer_claim(&other) == PM_ERR_CONFLICT);

    /* Same channel set, different ARR: conflict. */
    other = pwm1;
    other.channels = 0x04u;
    other.arr = 35999u;
    CHECK(pm_timer_claim(&other) == PM_ERR_CONFLICT);

    /* A tone on a timer that already carries PWM: conflict. */
    other = pwm1;
    other.owner_id = 7u;
    other.role = PM_TIMER_ROLE_TONE;
    other.channels = 0u;
    CHECK(pm_timer_claim(&other) == PM_ERR_CONFLICT);

    /* Free-running counter on another timer (3 = TIM3). */
    other.hw_id = 3u;
    other.owner_id = 5u;
    other.role = PM_TIMER_ROLE_COUNTER;
    other.psc = 0u;
    other.arr = PM_TIMER_ARR_FULL;
    other.channels = 0u;
    CHECK(pm_timer_claim(&other) == PM_OK);

    /* Counter with a partial ARR is not a counter. */
    {
        pm_timer_claim_t bad = other;

        bad.arr = 19999u;
        CHECK(pm_timer_claim(&bad) == PM_ERR_PARAM);
    }

    /* PWM cannot take a timer that is a free-running counter: this is the
       TIM2 echo/PWM collision from the board. */
    {
        pm_timer_claim_t pwmbad = pwm0;

        pwmbad.hw_id = 3u;
        pwmbad.owner_id = 6u;
        CHECK(pm_timer_claim(&pwmbad) == PM_ERR_CONFLICT);
    }

    /* Retiming updates every PWM claim on that timer. */
    CHECK(pm_timer_retime(2u, 1u, 31u, 64499u) == PM_OK);
    CHECK(pm_timer_retime(2u, 9u, 31u, 64499u) == PM_ERR_STATE);

    /* Release removes only that owner. */
    CHECK(pm_timer_release(2u, 0u) == PM_OK);
    CHECK(pm_timer_claims(2u) == 1u);
    CHECK(pm_timer_release(2u, 0u) == PM_ERR_STATE);

    /* Who holds the timer: index-addressable, owner and config included. */
    {
        pm_timer_claim_t seen;

        memset(&seen, 0, sizeof(seen));
        CHECK(pm_timer_claim_at(2u, 0u, &seen) == PM_OK);
        CHECK(seen.owner_id == 1u);             /* owner 0 was just released */
        CHECK(seen.role == PM_TIMER_ROLE_PWM);
        CHECK(seen.psc == 31u);                 /* retime above reached it */
        CHECK(seen.arr == 64499u);
        CHECK(seen.channels == 0x02u);
        CHECK(pm_timer_claim_at(2u, 1u, &seen) == PM_ERR_RANGE);
        CHECK(pm_timer_claim_at(2u, 0u, NULL) == PM_ERR_NULL);
        CHECK(pm_timer_claim_at(PM_TIMER_ID_MAX, 0u, &seen) == PM_ERR_RANGE);
    }

    /* Released timer can be claimed again, by a different owner. */
    CHECK(pm_timer_release(2u, 1u) == PM_OK);
    CHECK(pm_timer_claims(2u) == 0u);
    {
        pm_timer_claim_t again = pwm0;

        again.owner_id = 4u;
        CHECK(pm_timer_claim(&again) == PM_OK);
        CHECK(pm_timer_claims(2u) == 1u);
        CHECK(pm_timer_release(2u, 4u) == PM_OK);
    }

    /* Table capacity: 8 entries, the ninth distinct timer is refused. */
    pm_timer_reset();
    {
        uint8_t i;
        pm_timer_claim_t c;

        c.role     = PM_TIMER_ROLE_TONE;
        c.psc      = 719u;
        c.arr      = 49u;
        c.channels = 0u;
        for (i = 0u; i < PM_TIMER_CLAIM_MAX; i++) {
            c.hw_id = i;
            c.owner_id = 0u;
            CHECK(pm_timer_claim(&c) == PM_OK);
        }
        c.hw_id = 0u;
        c.owner_id = 1u;
        CHECK(pm_timer_claim(&c) == PM_ERR_CONFLICT);   /* timer taken */
        c.hw_id = 0u;
        c.role = PM_TIMER_ROLE_PWM;
        c.channels = 0x01u;
        c.psc = 0u;
        c.arr = 99u;
        CHECK(pm_timer_claim(&c) == PM_ERR_CONFLICT);
    }

    /* External occupancy: a timer started by code that never called this API
       (the board reads TIM2->CNT for echo while the motor runs) must be
       refused, not silently reconfigured. */
    pm_timer_reset();
    s_probe_busy_id = 2u;           /* TIM2 is the echo counter on the board */
    s_probe_calls   = 0;
    pm_timer_set_probe(timer_probe, NULL);
    {
        pm_timer_claim_t busy = pwm0;

        busy.hw_id    = 2u;
        busy.owner_id = 3u;
        CHECK(pm_timer_check(&busy) == PM_ERR_BUSY);   /* dry run sees it */
        CHECK(pm_timer_claim(&busy) == PM_ERR_BUSY);
        CHECK(pm_timer_claims(2u) == 0u);                  /* nothing recorded */

        /* Idle timer on the same run goes through (4 = TIM4). */
        busy.hw_id = 4u;
        CHECK(pm_timer_claim(&busy) == PM_OK);
        CHECK(pm_timer_claims(4u) == 1u);

        /* The two refusals stay distinguishable: 2 is BUSY (started by code
           we cannot see), 4 is CONFLICT (another module holds the channel). */
        busy.hw_id    = 4u;
        busy.owner_id = 8u;
        CHECK(pm_timer_claim(&busy) == PM_ERR_CONFLICT);
        busy.hw_id    = 2u;
        CHECK(pm_timer_claim(&busy) == PM_ERR_BUSY);
    }

    /* Once the model owns the timer it is legitimately busy (the probe watches
       CR1.CEN). The probe must not fire again or siblings would be refused. */
    s_probe_busy_id = 4u;
    s_probe_calls   = 0;
    {
        pm_timer_claim_t sib = pwm0;

        sib.hw_id    = 4u;
        sib.owner_id = 6u;
        sib.channels = 0x02u;
        CHECK(pm_timer_claim(&sib) == PM_OK);
        CHECK(pm_timer_claims(4u) == 2u);
        CHECK(s_probe_calls == 0);
    }

    /* pm_timer_reset() uninstalls the probe as well (power-on state). */
    pm_timer_reset();
    s_probe_busy_id = 4u;
    {
        pm_timer_claim_t c = pwm0;

        c.hw_id    = 4u;
        c.owner_id = 3u;
        CHECK(pm_timer_claim(&c) == PM_OK);
    }
    pm_timer_reset();
}

static unsigned s_guard_depth;
static unsigned s_guard_entries;

static uint32_t test_timer_lock_enter(void)
{
    ++s_guard_entries;
    return s_guard_depth++;
}

static void test_timer_lock_exit(uint32_t state)
{
    s_guard_depth = state;
}

static bool test_timer_locked_probe(void *ctx, uint8_t hw_id)
{
    PM_UNUSED(ctx);
    PM_UNUSED(hw_id);
    CHECK(s_guard_depth == 1u);
    return true;
}

static void test_timer_guard(void)
{
    const pm_timer_claim_t claim = {
        .hw_id = 2u, .owner_id = 1u, .role = PM_TIMER_ROLE_PWM, .channels = 1u,
    };

    pm_timer_set_critical(test_timer_lock_enter, test_timer_lock_exit);
    pm_timer_set_probe(test_timer_locked_probe, NULL);
    CHECK(pm_timer_claim(&claim) == PM_ERR_BUSY);
    CHECK(s_guard_depth == 0u);
    CHECK(pm_timer_release(claim.hw_id, claim.owner_id) == PM_ERR_STATE);
    CHECK(s_guard_depth == 0u);
    pm_timer_reset();
    CHECK(s_guard_entries == 4u);
    CHECK(s_guard_depth == 0u);
    pm_timer_set_critical(NULL, NULL);
}

void test_host_timers(void)
{
#if defined(PM_ENABLE_PWM)
    test_pwm_validation();
    test_pwm_ops();
    test_pwm_math();
#endif
    test_timer_arbiter();
    test_timer_guard();
}
