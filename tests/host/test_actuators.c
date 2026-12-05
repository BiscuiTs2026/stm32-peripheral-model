#include "test_host.h"

#if defined(PM_ENABLE_TONE)
static void test_tone(void)
{
    pm_tone_t t;
    pm_tone_cfg_t cfg;

    mock_reset();
    memset(&t, 0, sizeof(t));

    cfg.hw_id = 0u;
    cfg.freq_hz = 2000u;
    cfg.duty_permille = 50u;

    CHECK(pm_tone_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_tone_init(&t, NULL) == PM_ERR_NULL);

    cfg.freq_hz = PM_TONE_FREQ_MIN - 1u;
    CHECK(pm_tone_init(&t, &cfg) == PM_ERR_PARAM);
    cfg.freq_hz = PM_TONE_FREQ_MAX + 1u;
    CHECK(pm_tone_init(&t, &cfg) == PM_ERR_PARAM);
    cfg.freq_hz = 2000u;
    cfg.duty_permille = 0u;
    CHECK(pm_tone_init(&t, &cfg) == PM_ERR_PARAM);
    cfg.duty_permille = 1000u;
    CHECK(pm_tone_init(&t, &cfg) == PM_ERR_PARAM);
    cfg.duty_permille = 50u;
    cfg.hw_id = MOCK_TONE_COUNT;
    CHECK(pm_tone_init(&t, &cfg) == PM_ERR_RANGE);

    cfg.hw_id = 0u;
    CHECK(pm_tone_init(&t, &cfg) == PM_OK);
    CHECK(mock_tone_is_open(0u) == 1);
    CHECK(pm_tone_is_active(&t) == true);
    CHECK(pm_tone_frequency_hz(&t) == 2000u);
    CHECK(mock_tone_duty(0u) == 50u);
    CHECK(pm_tone_init(&t, &cfg) == PM_ERR_BUSY);

    CHECK(pm_tone_set(&t, 1000u, 100u) == PM_OK);
    CHECK(pm_tone_frequency_hz(&t) == 1000u);
    CHECK(mock_tone_frequency(0u) == 1000u);

    CHECK(pm_tone_off(&t) == PM_OK);
    CHECK(pm_tone_is_active(&t) == false);
    CHECK(mock_tone_is_active(0u) == 0);

    /* set() resumes the tone with the stored-facing values. */
    CHECK(pm_tone_set(&t, 440u, 500u) == PM_OK);
    CHECK(pm_tone_is_active(&t) == true);

    CHECK(pm_tone_deinit(&t) == PM_OK);
    CHECK(mock_tone_is_open(0u) == 0);
    CHECK(pm_tone_is_active(&t) == false);
    CHECK(pm_tone_deinit(&t) == PM_OK);
    CHECK(pm_tone_set(&t, 440u, 500u) == PM_ERR_STATE);
}
#endif /* PM_ENABLE_TONE */

#if defined(PM_ENABLE_TRACK)
static void test_track(void)
{
    pm_track_t t;
    pm_track_cfg_t cfg;
    bool on_line = false;

    mock_reset();
    memset(&t, 0, sizeof(t));

    cfg.hw_id = 0u;
    cfg.active_level = (uint8_t)PM_GPIO_LEVEL_LOW;

    CHECK(pm_track_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_track_init(&t, NULL) == PM_ERR_NULL);
    cfg.active_level = 7u;
    CHECK(pm_track_init(&t, &cfg) == PM_ERR_PARAM);
    cfg.active_level = (uint8_t)PM_GPIO_LEVEL_LOW;
    cfg.hw_id = MOCK_TRACK_COUNT;
    CHECK(pm_track_init(&t, &cfg) == PM_ERR_RANGE);

    cfg.hw_id = 0u;
    CHECK(pm_track_init(&t, &cfg) == PM_OK);
    CHECK(mock_track_is_open(0u) == 1);
    CHECK(pm_track_init(&t, &cfg) == PM_ERR_BUSY);

    /* Active low: the pin low means "on the line". */
    mock_track_set_level(0u, PM_GPIO_LEVEL_HIGH);
    CHECK(pm_track_read_raw(&t, &on_line) == PM_OK);
    CHECK(on_line == false);
    mock_track_set_level(0u, PM_GPIO_LEVEL_LOW);
    CHECK(pm_track_read_raw(&t, &on_line) == PM_OK);
    CHECK(on_line == true);

    CHECK(pm_track_read_raw(&t, NULL) == PM_ERR_NULL);
    CHECK(pm_track_deinit(&t) == PM_OK);
    CHECK(mock_track_is_open(0u) == 0);
    CHECK(pm_track_deinit(&t) == PM_OK);
    CHECK(pm_track_read_raw(&t, &on_line) == PM_ERR_STATE);
}
#endif /* PM_ENABLE_TRACK */

#if defined(PM_ENABLE_ENCODER)
static void test_encoder(void)
{
    pm_encoder_t e;
    pm_encoder_cfg_t cfg;

    mock_reset();
    memset(&e, 0, sizeof(e));
    cfg.hw_id = 0u;
    cfg.invert = 0u;
    cfg.has_button = 0u;

    CHECK(pm_encoder_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_encoder_init(&e, NULL) == PM_ERR_NULL);
    cfg.hw_id = MOCK_ENCODER_COUNT;
    CHECK(pm_encoder_init(&e, &cfg) == PM_ERR_RANGE);
    cfg.hw_id = 0u;

    /* Start from a non-zero state to prove the port's initial AB is adopted. */
    mock_encoder_set_initial_ab(0u, 3u);
    CHECK(pm_encoder_init(&e, &cfg) == PM_OK);
    CHECK(pm_encoder_last_ab(&e) == 3u);
    CHECK(pm_encoder_count(&e) == 0);
    CHECK(pm_encoder_init(&e, &cfg) == PM_ERR_BUSY);

    /* 11 -> 10 -> 00 -> 01 -> 11 is forward: +4. */
    pm_encoder_hw_edge(&e, 2u);
    pm_encoder_hw_edge(&e, 0u);
    pm_encoder_hw_edge(&e, 1u);
    pm_encoder_hw_edge(&e, 3u);
    CHECK(pm_encoder_count(&e) == 4);

    /* Reverse: 11 -> 01 -> 00 -> 10 -> 11 is -4. */
    pm_encoder_hw_edge(&e, 1u);
    pm_encoder_hw_edge(&e, 0u);
    pm_encoder_hw_edge(&e, 2u);
    pm_encoder_hw_edge(&e, 3u);
    CHECK(pm_encoder_count(&e) == 0);

    /* Diagonal jump (missed edge) does not count. */
    pm_encoder_hw_edge(&e, 0u);
    CHECK(pm_encoder_count(&e) == 0);
    CHECK(pm_encoder_last_ab(&e) == 0u);

    CHECK(pm_encoder_reset(&e) == PM_OK);
    CHECK(pm_encoder_count(&e) == 0);

    /* invert swaps A and B: AB 01 is decoded as 10, which is -1 from 00. */
    CHECK(pm_encoder_deinit(&e) == PM_OK);
    cfg.invert = 1u;
    mock_encoder_set_initial_ab(0u, 0u);
    CHECK(pm_encoder_init(&e, &cfg) == PM_OK);
    pm_encoder_hw_edge(&e, 1u);
    CHECK(pm_encoder_count(&e) == -1);
    CHECK(pm_encoder_last_ab(&e) == 2u);

    CHECK(pm_encoder_deinit(&e) == PM_OK);
    CHECK(pm_encoder_count(&e) == 0);
    CHECK(pm_encoder_reset(&e) == PM_ERR_STATE);

    /* Optional push button: absent by default, never an error. */
    {
        bool pressed = true;

        CHECK(pm_encoder_has_button(&e) == false);
        CHECK(pm_encoder_button(NULL, &pressed) == PM_ERR_NULL);
        CHECK(pm_encoder_button(&e, NULL) == PM_ERR_NULL);
        CHECK(pm_encoder_button(&e, &pressed) == PM_ERR_STATE);
        CHECK(pressed == true);          /* untouched while uninitialised */

        cfg.invert     = 0u;
        cfg.has_button = 0u;
        CHECK(pm_encoder_init(&e, &cfg) == PM_OK);
        CHECK(pm_encoder_has_button(&e) == false);
        CHECK(pm_encoder_button(&e, &pressed) == PM_ERR_DISABLED);
        CHECK(pressed == false);         /* a defined answer, not a fault */
        CHECK(pm_encoder_deinit(&e) == PM_OK);
        CHECK(pm_encoder_has_button(&e) == false);

        /* Configured: the state is really read from the port. */
        cfg.has_button = 1u;
        mock_encoder_set_button(0u, 1);
        CHECK(pm_encoder_init(&e, &cfg) == PM_OK);
        CHECK(pm_encoder_has_button(&e) == true);
        CHECK(pm_encoder_button(&e, &pressed) == PM_OK);
        CHECK(pressed == true);
        mock_encoder_set_button(0u, 0);
        CHECK(pm_encoder_button(&e, &pressed) == PM_OK);
        CHECK(pressed == false);
        CHECK(pm_encoder_deinit(&e) == PM_OK);
        CHECK(pm_encoder_has_button(&e) == false);
    }
}
#endif /* PM_ENABLE_ENCODER */

#if defined(PM_ENABLE_RELAY)
static void test_relay(void)
{
    pm_relay_t a;
    pm_relay_t b;
    pm_relay_cfg_t cfg;

    mock_reset();
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));

    CHECK(pm_relay_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_relay_init(&a, NULL) == PM_ERR_NULL);

    /* A zero-initialised config carries UNSET: rejected, never defaulted. */
    memset(&cfg, 0, sizeof(cfg));
    cfg.pin.id = 0u;
    CHECK(cfg.active_level == PM_RELAY_ACTIVE_UNSET);
    CHECK(pm_relay_init(&a, &cfg) == PM_ERR_PARAM);
    CHECK(mock_gpio_is_configured(0u) == 0);

    /* Unknown pin is a range error, not a silent no-op. */
    cfg.pin.id = MOCK_GPIO_COUNT;
    cfg.active_level = PM_RELAY_ACTIVE_HIGH;
    CHECK(pm_relay_init(&a, &cfg) == PM_ERR_RANGE);

    /* Active-high on pin 0: init must leave it de-energised (low). */
    cfg.pin.id = 0u;
    CHECK(pm_relay_init(&a, &cfg) == PM_OK);
    CHECK(mock_gpio_level(0u) == PM_GPIO_LEVEL_LOW);
    CHECK(pm_relay_is_on(&a) == false);
    CHECK(pm_relay_init(&a, &cfg) == PM_ERR_BUSY);

    CHECK(pm_relay_on(&a) == PM_OK);
    CHECK(mock_gpio_level(0u) == PM_GPIO_LEVEL_HIGH);
    CHECK(pm_relay_is_on(&a) == true);
    CHECK(pm_relay_toggle(&a) == PM_OK);
    CHECK(mock_gpio_level(0u) == PM_GPIO_LEVEL_LOW);
    CHECK(pm_relay_set(&a, true) == PM_OK);
    CHECK(pm_relay_is_on(&a) == true);
    CHECK(pm_relay_off(&a) == PM_OK);
    CHECK(mock_gpio_level(0u) == PM_GPIO_LEVEL_LOW);

    /* Active-low on pin 1: same API, inverted electrical level. */
    cfg.pin.id = 1u;
    cfg.active_level = PM_RELAY_ACTIVE_LOW;
    CHECK(pm_relay_init(&b, &cfg) == PM_OK);
    CHECK(mock_gpio_level(1u) == PM_GPIO_LEVEL_HIGH);   /* inactive = high */
    CHECK(pm_relay_on(&b) == PM_OK);
    CHECK(mock_gpio_level(1u) == PM_GPIO_LEVEL_LOW);    /* active = low */
    CHECK(pm_relay_is_on(&b) == true);

    /* Two instances, interleaved: each keeps its own state and pin. */
    CHECK(pm_relay_on(&a) == PM_OK);
    CHECK(mock_gpio_level(0u) == PM_GPIO_LEVEL_HIGH);
    CHECK(mock_gpio_level(1u) == PM_GPIO_LEVEL_LOW);    /* B untouched */
    CHECK(pm_relay_off(&b) == PM_OK);
    CHECK(mock_gpio_level(0u) == PM_GPIO_LEVEL_HIGH);   /* A untouched */
    CHECK(pm_relay_is_on(&b) == false);
    CHECK(pm_relay_is_on(&a) == true);

    /* Deinit is fail-safe: the load goes back to the inactive level. */
    CHECK(pm_relay_on(&b) == PM_OK);
    CHECK(pm_relay_deinit(&a) == PM_OK);
    CHECK(mock_gpio_level(0u) == PM_GPIO_LEVEL_LOW);
    CHECK(pm_relay_is_on(&a) == false);
    CHECK(pm_relay_deinit(&a) == PM_OK);                /* idempotent */
    CHECK(pm_relay_on(&a) == PM_ERR_STATE);             /* no longer usable */
    CHECK(pm_relay_is_on(&b) == true);                  /* B still alive */
}
#endif /* PM_ENABLE_RELAY */

#if defined(PM_ENABLE_MOTOR)
static void pwm_open(pm_pwm_t *p, uint8_t hw_id, uint32_t freq_hz)
{
    pm_pwm_cfg_t cfg;

    memset(&cfg, 0, sizeof(cfg));
    cfg.hw_id = hw_id;
    cfg.freq_hz = freq_hz;
    cfg.duty_permille = 0u;
    CHECK(pm_pwm_init(p, &cfg) == PM_OK);
}

static void test_motor(void)
{
    pm_pwm_t a;
    pm_pwm_t b;
    pm_pwm_t c;
    pm_motor_t m1;
    pm_motor_t m2;
    pm_motor_t mu;
    pm_motor_cfg_t cfg;
    uint16_t coast_pair[2];

    mock_reset();
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    memset(&c, 0, sizeof(c));
    memset(&m1, 0, sizeof(m1));
    memset(&m2, 0, sizeof(m2));
    memset(&mu, 0, sizeof(mu));

    pwm_open(&a, 0u, 20000u);
    pwm_open(&b, 1u, 20000u);
    pwm_open(&c, 2u, 10000u);   /* deliberately different frequency */

    memset(&cfg, 0, sizeof(cfg));
    CHECK(pm_motor_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_motor_init(&m1, NULL) == PM_ERR_NULL);

    cfg.in1 = &a;
    cfg.in2 = &b;

    /* UNSET (zero-initialised) means "no swap", i.e. the same as OFF. */
    CHECK(pm_motor_init(&mu, &cfg) == PM_OK);
    CHECK(pm_motor_set(&mu, 250u, PM_MOTOR_DIR_FORWARD) == PM_OK);
    CHECK(mock_pwm_duty(0u) == 250u);
    CHECK(mock_pwm_duty(1u) == 0u);
    CHECK(pm_motor_stop(&mu, PM_MOTOR_STOP_COAST) == PM_OK);

    /* Anything outside UNSET/OFF/ON is still a parameter error. */
    cfg.invert = (pm_motor_invert_t)3;
    CHECK(pm_motor_init(&m1, &cfg) == PM_ERR_PARAM);
    cfg.invert = PM_MOTOR_INVERT_OFF;

    cfg.in2 = &a;
    CHECK(pm_motor_init(&m1, &cfg) == PM_ERR_PARAM);    /* same channel twice */
    cfg.in2 = &b;

    /* Closed channel is a state error, not a silent coast. */
    {
        pm_pwm_t closed;

        memset(&closed, 0, sizeof(closed));
        cfg.in2 = &closed;
        CHECK(pm_motor_init(&m1, &cfg) == PM_ERR_STATE);
        cfg.in2 = &b;
    }

    /* Same timer, two periods: the TIM2 collision in miniature. */
    cfg.in1 = &c;
    CHECK(pm_motor_init(&m1, &cfg) == PM_ERR_CONFLICT);
    cfg.in1 = &a;

    CHECK(pm_motor_init(&m1, &cfg) == PM_OK);
    CHECK(pm_motor_state(&m1) == PM_MOTOR_STATE_STOP_COAST);
    CHECK(mock_pwm_duty(0u) == 0u);
    CHECK(mock_pwm_duty(1u) == 0u);
    CHECK(pm_motor_init(&m1, &cfg) == PM_ERR_BUSY);

    /* Forward: duty on IN1, IN2 held low. */
    CHECK(pm_motor_set(&m1, 500u, PM_MOTOR_DIR_FORWARD) == PM_OK);
    CHECK(mock_pwm_duty(0u) == 500u);
    CHECK(mock_pwm_duty(1u) == 0u);
    CHECK(pm_motor_state(&m1) == PM_MOTOR_STATE_RUN);
    CHECK(pm_motor_is_running(&m1) == true);

    /* Reverse really moves the duty onto the other input. */
    CHECK(pm_motor_set(&m1, 300u, PM_MOTOR_DIR_REVERSE) == PM_OK);
    CHECK(mock_pwm_duty(0u) == 0u);
    CHECK(mock_pwm_duty(1u) == 300u);
    CHECK(pm_motor_dir(&m1) == PM_MOTOR_DIR_REVERSE);
    CHECK(pm_motor_duty_permille(&m1) == 300u);

    /* duty 0 is a coast, whatever direction was asked for. */
    CHECK(pm_motor_set(&m1, 0u, PM_MOTOR_DIR_FORWARD) == PM_OK);
    CHECK(mock_pwm_duty(0u) == 0u);
    CHECK(mock_pwm_duty(1u) == 0u);
    CHECK(pm_motor_state(&m1) == PM_MOTOR_STATE_STOP_COAST);
    CHECK(pm_motor_is_running(&m1) == false);

    /* Brake: both inputs at 1000 permille, no drive reported. */
    CHECK(pm_motor_stop(&m1, PM_MOTOR_STOP_BRAKE) == PM_OK);
    CHECK(mock_pwm_duty(0u) == 1000u);
    CHECK(mock_pwm_duty(1u) == 1000u);
    CHECK(pm_motor_state(&m1) == PM_MOTOR_STATE_STOP_BRAKE);
    CHECK(pm_motor_is_running(&m1) == false);
    CHECK(pm_motor_duty_permille(&m1) == 0u);

    /* Leaving brake is immediate: no duty left sitting at 1000. */
    CHECK(pm_motor_set(&m1, 600u, PM_MOTOR_DIR_FORWARD) == PM_OK);
    CHECK(mock_pwm_duty(0u) == 600u);
    CHECK(mock_pwm_duty(1u) == 0u);
    CHECK(pm_motor_state(&m1) == PM_MOTOR_STATE_RUN);

    /* Equivalence: set(0) and stop(COAST) produce the same electrical
     * state; both differ from brake. */
    CHECK(pm_motor_set(&m1, 0u, PM_MOTOR_DIR_REVERSE) == PM_OK);
    coast_pair[0] = mock_pwm_duty(0u);
    coast_pair[1] = mock_pwm_duty(1u);
    CHECK(pm_motor_stop(&m1, PM_MOTOR_STOP_COAST) == PM_OK);
    CHECK(mock_pwm_duty(0u) == coast_pair[0]);
    CHECK(mock_pwm_duty(1u) == coast_pair[1]);
    CHECK(coast_pair[0] == 0u);
    CHECK(coast_pair[1] == 0u);
    CHECK(pm_motor_stop(&m1, PM_MOTOR_STOP_BRAKE) == PM_OK);
    CHECK(mock_pwm_duty(0u) != coast_pair[0]);
    CHECK(mock_pwm_duty(1u) != coast_pair[1]);
    CHECK(pm_motor_stop(&m1, PM_MOTOR_STOP_COAST) == PM_OK);

    /* Second instance: invert swaps which input carries the duty. The backend
     * exposes three channels (two motors + one servo), so m1 is torn down
     * before m2 opens its pair. */
    CHECK(pm_motor_deinit(&m1) == PM_OK);
    CHECK(mock_pwm_duty(0u) == 0u);
    CHECK(mock_pwm_duty(1u) == 0u);
    CHECK(pm_pwm_deinit(&c) == PM_OK);
    pwm_open(&c, 2u, 20000u);
    cfg.in1 = &c;
    cfg.in2 = &b;
    cfg.invert = PM_MOTOR_INVERT_ON;
    CHECK(pm_motor_init(&m2, &cfg) == PM_OK);

    CHECK(pm_motor_set(&m2, 400u, PM_MOTOR_DIR_FORWARD) == PM_OK);
    CHECK(mock_pwm_duty(2u) == 0u);     /* inverted -> IN2 */
    CHECK(mock_pwm_duty(1u) == 400u);
    CHECK(pm_motor_state(&m2) == PM_MOTOR_STATE_RUN);

    CHECK(pm_motor_stop(&m2, PM_MOTOR_STOP_COAST) == PM_OK);
    CHECK(mock_pwm_duty(2u) == 0u);
    CHECK(mock_pwm_duty(1u) == 0u);
    CHECK(mock_pwm_is_open(0u) == 1);   /* m1's channel stayed open, untouched */

    CHECK(pm_motor_deinit(&m2) == PM_OK);
    CHECK(pm_motor_deinit(&m2) == PM_OK);               /* idempotent */
    CHECK(pm_motor_set(&m2, 100u, PM_MOTOR_DIR_FORWARD) == PM_ERR_STATE);
}
#endif /* PM_ENABLE_MOTOR */

#if defined(PM_ENABLE_SERVO)
static void test_servo(void)
{
    pm_servo_t      s;
    pm_servo_cfg_t  cfg;
    pm_servo_range_t r;
    uint16_t        pulse = 0u;
    uint16_t        angle = 0u;

    mock_reset();
    memset(&s, 0, sizeof(s));
    memset(&cfg, 0, sizeof(cfg));

    /* ---- pure angle -> pulse mapping ---- */
    r.angle_min_deg  = PM_SERVO_SG90_ANGLE_MIN;
    r.angle_max_deg  = PM_SERVO_SG90_ANGLE_MAX;
    r.pulse_min_us   = PM_SERVO_SG90_PULSE_MIN_US;
    r.pulse_max_us   = PM_SERVO_SG90_PULSE_MAX_US;

    CHECK(pm_servo_pulse_from_angle(NULL, 90u, &pulse) == PM_ERR_NULL);
    CHECK(pm_servo_pulse_from_angle(&r, 90u, NULL) == PM_ERR_NULL);
    CHECK(pm_servo_pulse_from_angle(&r, 0u, &pulse) == PM_OK);
    CHECK(pulse == 500u);
    CHECK(pm_servo_pulse_from_angle(&r, 90u, &pulse) == PM_OK);
    CHECK(pulse == 1500u);                 /* centre must be exact */
    CHECK(pm_servo_pulse_from_angle(&r, 180u, &pulse) == PM_OK);
    CHECK(pulse == 2500u);
    CHECK(pm_servo_pulse_from_angle(&r, 181u, &pulse) == PM_ERR_RANGE);

    /* Degenerate ranges are caller bugs, never defaulted. */
    {
        pm_servo_range_t bad = r;

        bad.angle_max_deg = bad.angle_min_deg;
        CHECK(pm_servo_pulse_from_angle(&bad, 0u, &pulse) == PM_ERR_PARAM);
        bad = r;
        bad.pulse_min_us = 0u;
        CHECK(pm_servo_pulse_from_angle(&bad, 90u, &pulse) == PM_ERR_PARAM);
        bad = r;
        bad.pulse_max_us = bad.pulse_min_us;
        CHECK(pm_servo_pulse_from_angle(&bad, 90u, &pulse) == PM_ERR_PARAM);
    }

    /* A different servo means different numbers, same logic. */
    {
        pm_servo_range_t mg = r;

        mg.angle_min_deg = 10u;
        mg.angle_max_deg = 170u;
        mg.pulse_min_us  = 600u;
        mg.pulse_max_us  = 2400u;
        CHECK(pm_servo_pulse_from_angle(&mg, 10u, &pulse) == PM_OK);
        CHECK(pulse == 600u);
        CHECK(pm_servo_pulse_from_angle(&mg, 90u, &pulse) == PM_OK);
        CHECK(pulse == 1500u);
        CHECK(pm_servo_pulse_from_angle(&mg, 170u, &pulse) == PM_OK);
        CHECK(pulse == 2400u);
        CHECK(pm_servo_pulse_from_angle(&mg, 9u, &pulse) == PM_ERR_RANGE);
    }

    /* ---- device model ---- */
    CHECK(pm_servo_init(NULL, &cfg) == PM_ERR_NULL);
    CHECK(pm_servo_init(&s, NULL) == PM_ERR_NULL);

    cfg.hw_id           = 0u;
    cfg.freq_hz         = 50u;
    cfg.range           = r;
    cfg.start_angle_deg = 200u;
    CHECK(pm_servo_init(&s, &cfg) == PM_ERR_RANGE);   /* start angle outside */
    CHECK(mock_pwm_is_open(0u) == 0);

    cfg.start_angle_deg = 90u;
    cfg.freq_hz         = 0u;
    CHECK(pm_servo_init(&s, &cfg) == PM_ERR_PARAM);   /* no frame rate */
    cfg.freq_hz = 1000u;
    CHECK(pm_servo_init(&s, &cfg) == PM_ERR_RANGE);   /* 1 ms frame < 2.5 ms */
    cfg.freq_hz = 50u;

    cfg.hw_id = MOCK_PWM_COUNT;
    CHECK(pm_servo_init(&s, &cfg) == PM_ERR_RANGE);   /* unknown channel */
    cfg.hw_id = 0u;

    CHECK(pm_servo_init(&s, &cfg) == PM_OK);
    CHECK(mock_pwm_is_open(0u) == 1);
    CHECK(mock_pwm_frequency(0u) == 50u);
    CHECK(mock_pwm_duty(0u) == 75u);                  /* 1500 us of 20 ms */
    CHECK(pm_servo_get_angle(&s, &angle) == PM_OK);
    CHECK(angle == 90u);
    CHECK(pm_servo_init(&s, &cfg) == PM_ERR_BUSY);

    CHECK(pm_servo_set_angle(&s, 0u) == PM_OK);
    CHECK(mock_pwm_duty(0u) == 25u);
    CHECK(pm_servo_set_angle(&s, 180u) == PM_OK);
    CHECK(mock_pwm_duty(0u) == 125u);

    /* Out of range keeps the previous position untouched. */
    CHECK(pm_servo_set_angle(&s, 181u) == PM_ERR_RANGE);
    CHECK(mock_pwm_duty(0u) == 125u);
    CHECK(pm_servo_get_angle(&s, &angle) == PM_OK);
    CHECK(angle == 180u);

    /* A different frame rate is just a parameter: 333 Hz -> 3.003 ms frame. */
    {
        pm_servo_t fast;
        pm_servo_cfg_t fcfg = cfg;

        memset(&fast, 0, sizeof(fast));
        fcfg.hw_id   = 2u;
        fcfg.freq_hz = 333u;
        CHECK(pm_servo_init(&fast, &fcfg) == PM_OK);
        CHECK(mock_pwm_frequency(2u) == 333u);
        CHECK(mock_pwm_duty(2u) == 500u);             /* 1500 us / 3003 us */
        CHECK(pm_servo_set_angle(&fast, 0u) == PM_OK);
        CHECK(mock_pwm_duty(2u) == 167u);             /* 500 us / 3003 us */
        CHECK(pm_servo_deinit(&fast) == PM_OK);
        CHECK(mock_pwm_is_open(2u) == 0);
    }

    /* A channel already owned elsewhere is reported, not stolen. */
    {
        pm_pwm_t       other;
        pm_pwm_cfg_t   ocfg;
        pm_servo_t     busy;
        pm_servo_cfg_t bcfg = cfg;

        memset(&other, 0, sizeof(other));
        memset(&ocfg, 0, sizeof(ocfg));
        memset(&busy, 0, sizeof(busy));
        ocfg.hw_id   = 1u;
        ocfg.freq_hz = 50u;
        CHECK(pm_pwm_init(&other, &ocfg) == PM_OK);
        bcfg.hw_id = 1u;
        CHECK(pm_servo_init(&busy, &bcfg) == PM_ERR_BUSY);
        CHECK(pm_pwm_deinit(&other) == PM_OK);
    }

    CHECK(pm_servo_deinit(&s) == PM_OK);
    CHECK(mock_pwm_is_open(0u) == 0);
    CHECK(pm_servo_get_angle(&s, &angle) == PM_ERR_STATE);
    CHECK(pm_servo_set_angle(&s, 90u) == PM_ERR_STATE);
    CHECK(pm_servo_deinit(&s) == PM_ERR_STATE);
}
#endif /* PM_ENABLE_SERVO */

void test_host_actuators(void)
{
#if defined(PM_ENABLE_TONE)
    test_tone();
#endif
#if defined(PM_ENABLE_TRACK)
    test_track();
#endif
#if defined(PM_ENABLE_ENCODER)
    test_encoder();
#endif
#if defined(PM_ENABLE_RELAY)
    test_relay();
#endif
#if defined(PM_ENABLE_MOTOR)
    test_motor();
#endif
#if defined(PM_ENABLE_SERVO)
    test_servo();
#endif
}
