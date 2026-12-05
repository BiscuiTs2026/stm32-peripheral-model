#include "pm_port_stm32f1.h"
#include "pm_f1_interrupts.h"
#include "pm_config.h"
#include "pm_osal.h"
#ifndef PM_F1_BOARD_HEADER
#define PM_F1_BOARD_HEADER "board_f103c8.h"
#endif
#include PM_F1_BOARD_HEADER
#include "pm_pwm.h"
#include "pm_tone.h"
#include "pm_timer.h"
#include <string.h>

#if defined(PM_ENABLE_PWM) || defined(PM_ENABLE_TONE)
/* APB1 timer clock doubles when the APB1 prescaler is not 1. Shared by every
 * module that owns a TIMx on this chip (PWM, tone). */
static uint32_t f1_apb1_timer_clock(void)
{
    uint32_t pclk1 = HAL_RCC_GetPCLK1Freq();

    return (((RCC->CFGR & RCC_CFGR_PPRE1) == RCC_CFGR_PPRE1_DIV1) ? pclk1
                                                                  : (pclk1 * 2u));
}

/* Non-model firmware on this board drives timers directly: the echo reader in
 * main.c polls TIM2->CNT while the motor runs, and a CubeMX-style init may have
 * remapped a timer to other pins. Both leave a mark that needs no cooperation
 * from the other driver: a running counter (CR1.CEN) or a non-zero AFIO remap.
 * Reading registers only; the probe never writes.
 * timer_index follows board_timer_id_t and equals the timer number:
 * 2 = TIM2, 3 = TIM3, 4 = TIM4. */
bool pm_f1_timer_externally_busy(void *ctx, uint8_t hw_id)
{
    TIM_TypeDef *inst;
    uint32_t     remap_mask;

    (void)ctx;
    switch (hw_id) {
    case 2u:
        inst       = TIM2;
        remap_mask = 0x00000300u;   /* AFIO_MAPR TIM2_REMAP[1:0] */
        break;
    case 3u:
        inst       = TIM3;
        remap_mask = 0x00000C00u;   /* AFIO_MAPR TIM3_REMAP[1:0] */
        break;
    case 4u:
        inst       = TIM4;
        remap_mask = 0x00001000u;   /* AFIO_MAPR TIM4_REMAP */
        break;
    default:
        return true;                /* unknown timer: never take it over */
    }

    if ((inst->CR1 & TIM_CR1_CEN) != 0u) {
        return true;
    }
    return (AFIO->MAPR & remap_mask) != 0u;
}
#endif

#if defined(PM_ENABLE_PWM)
/* ------------------------------------------------------------------- PWM */

#define PM_F1_TIMER_FIRST     2u      /* board_timer_id_t value of TIM2 */
#define PM_F1_PWM_TIMER_COUNT 3u
#define PM_F1_PWM_NO_CHANNEL  0xFFu

typedef struct {
    TIM_TypeDef      *inst;
    TIM_HandleTypeDef htim;
    uint8_t           inited;
    uint8_t           open_mask;   /* bit n = TIM_CHANNEL_(n+1) is open */
    uint32_t          freq_req;    /* requested period shared by the channels */
    uint16_t          psc;         /* PSC register value (division factor - 1) */
    uint16_t          arr;         /* ARR register value (period ticks - 1) */
} pm_f1_pwm_timer_t;

typedef struct {
    uint8_t  opened;
    uint8_t  enabled;
    uint8_t  ch_index;
    uint16_t permille;
} pm_f1_pwm_ch_t;

/* timer_index uses board_timer_id_t, i.e. the timer number: 2/3/4 = TIM2/3/4.
 * The array is dense, so index it by (timer_index - PM_F1_TIMER_FIRST). */
static pm_f1_pwm_timer_t s_pwm_timer[PM_F1_PWM_TIMER_COUNT] = {
    { .inst = TIM2 },
    { .inst = TIM3 },
    { .inst = TIM4 },
};

static pm_f1_pwm_ch_t s_pwm[PM_F1_PWM_COUNT];

#if defined(PM_ENABLE_TONE)
/* Defined next to pwm_uses_gpio(); declared here because PWM opens first. */
static bool tone_uses_gpio(GPIO_TypeDef *port, uint16_t pin);
#endif

static uint8_t pwm_channel_index(uint32_t channel)
{
    switch (channel) {
    case TIM_CHANNEL_1: return 0u;
    case TIM_CHANNEL_2: return 1u;
    case TIM_CHANNEL_3: return 2u;
    case TIM_CHANNEL_4: return 3u;
    default:            return PM_F1_PWM_NO_CHANNEL;
    }
}

static void pwm_timer_clk_enable(TIM_TypeDef *inst)
{
    if (inst == TIM2) {
        __HAL_RCC_TIM2_CLK_ENABLE();
    } else if (inst == TIM3) {
        __HAL_RCC_TIM3_CLK_ENABLE();
    } else if (inst == TIM4) {
        __HAL_RCC_TIM4_CLK_ENABLE();
    }
}

static uint32_t pwm_actual_hz(const pm_f1_pwm_timer_t *t)
{
    return f1_apb1_timer_clock() /
           ((uint32_t)(t->psc + 1u) * ((uint32_t)t->arr + 1u));
}

static void pwm_gpio_init(const pm_f1_pwm_pins_t *pins)
{
    GPIO_InitTypeDef init;

    pm_f1_gpio_clock_enable(pins->port);

    init.Pin   = pins->pin;
    init.Mode  = GPIO_MODE_AF_PP;
    init.Pull  = GPIO_NOPULL;
    init.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(pins->port, &init);
}

static pm_err_t pwm_channel_config(pm_f1_pwm_timer_t *t, uint32_t channel,
                                   uint16_t permille)
{
    TIM_OC_InitTypeDef oc;

    oc.OCMode       = TIM_OCMODE_PWM1;
    oc.Pulse        = pm_pwm_compare_count(t->arr, permille);
    oc.OCPolarity   = TIM_OCPOLARITY_HIGH;
    oc.OCNPolarity  = TIM_OCNPOLARITY_HIGH;
    oc.OCFastMode   = TIM_OCFAST_DISABLE;
    oc.OCIdleState  = TIM_OCIDLESTATE_RESET;
    oc.OCNIdleState = TIM_OCNIDLESTATE_RESET;

    return (HAL_TIM_PWM_ConfigChannel(&t->htim, &oc, channel) == HAL_OK)
               ? PM_OK
               : PM_ERR_IO;
}

/* Re-applies the stored duty of every open channel after a period change. */
static void pwm_refresh_compare(pm_f1_pwm_timer_t *t, uint8_t timer_index,
                                const pm_f1_pwm_ctx_t *c)
{
    uint8_t i;
    uint8_t n = (c->count < PM_F1_PWM_COUNT) ? c->count : PM_F1_PWM_COUNT;

    for (i = 0u; i < n; i++) {
        const pm_f1_pwm_pins_t *pins = &c->pins[i];

        if ((s_pwm[i].opened != 0u) && (pins->timer_index == timer_index)) {
            __HAL_TIM_SET_COMPARE(&t->htim, pins->channel,
                                  pm_pwm_compare_count(t->arr, s_pwm[i].permille));
        }
    }
}

static pm_err_t f1_pwm_open(void *ctx, pm_pwm_t *p, const pm_pwm_cfg_t *cfg,
                            uint32_t *actual_hz)
{
    const pm_f1_pwm_ctx_t  *c = (const pm_f1_pwm_ctx_t *)ctx;
    const pm_f1_pwm_pins_t *pins;
    pm_f1_pwm_timer_t      *t;
    pm_f1_pwm_ch_t         *ch;
    uint8_t                 ci;
    uint16_t                psc;
    uint16_t                arr;
    pm_err_t                rc;

    if ((c == NULL) || (p == NULL) || (cfg == NULL) || (actual_hz == NULL)) {
        return PM_ERR_NULL;
    }
    if ((cfg->hw_id >= PM_F1_PWM_COUNT) || (cfg->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }

    ch = &s_pwm[cfg->hw_id];
    if (ch->opened != 0u) {
        return PM_ERR_BUSY;
    }

    pins = &c->pins[cfg->hw_id];
    if ((pins->port == NULL) || (pins->pin == 0u) || (pins->inst == NULL)) {
        return PM_ERR_PARAM;
    }
#if defined(PM_ENABLE_TONE)
    /* Symmetric with the tone side: a pin belongs to one backend only. */
    if (tone_uses_gpio(pins->port, pins->pin)) {
        return PM_ERR_CONFLICT;
    }
#endif
    if ((pins->timer_index < PM_F1_TIMER_FIRST) ||
        (pins->timer_index >= (PM_F1_TIMER_FIRST + PM_F1_PWM_TIMER_COUNT))) {
        return PM_ERR_PARAM;
    }
    ci = pwm_channel_index(pins->channel);
    if (ci == PM_F1_PWM_NO_CHANNEL) {
        return PM_ERR_PARAM;
    }

    t = &s_pwm_timer[pins->timer_index - PM_F1_TIMER_FIRST];
    if (t->inst != pins->inst) {
        return PM_ERR_PARAM;
    }

    if (t->open_mask != 0u) {
        /* A sibling already owns the time base: the period must match. */
        if (t->freq_req != cfg->freq_hz) {
            return PM_ERR_BUSY;
        }
        psc = t->psc;
        arr = t->arr;
    } else {
        pm_pwm_timing_t timing;

        rc = pm_pwm_timing_compute(f1_apb1_timer_clock(), cfg->freq_hz,
                                   &timing);
        if (rc != PM_OK) {
            return rc;
        }
        psc = timing.psc;
        arr = timing.arr;
    }

    /* Declare the timer before touching a register: another module (tone or,
     * later, a counter) already on this TIM means PM_ERR_CONFLICT instead of
     * silently rewriting its time base (docs/00-contract.md section 20). */
    {
        pm_timer_claim_t claim;

        claim.hw_id    = pins->timer_index;
        claim.owner_id = cfg->hw_id;
        claim.role     = PM_TIMER_ROLE_PWM;
        claim.psc      = psc;
        claim.arr      = arr;
        claim.channels = (uint8_t)(1u << ci);

        rc = pm_timer_claim(&claim);
        if (rc != PM_OK) {
            return rc;
        }
    }

    /* Mandatory self-check of the exact pair about to be programmed. */
    if (!pm_pwm_timing_matches(f1_apb1_timer_clock(), psc, arr, cfg->freq_hz,
                               10u)) {
        (void)pm_timer_release(pins->timer_index, cfg->hw_id);
        return PM_ERR_PARAM;
    }

    if (t->open_mask == 0u) {
        pwm_timer_clk_enable(t->inst);
        t->psc    = psc;
        t->arr    = arr;
        t->freq_req = cfg->freq_hz;

        t->htim.Instance               = t->inst;
        t->htim.Init.Prescaler         = psc;
        t->htim.Init.CounterMode       = TIM_COUNTERMODE_UP;
        t->htim.Init.Period            = arr;
        t->htim.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
        t->htim.Init.RepetitionCounter = 0u;
        t->htim.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

        if (HAL_TIM_PWM_Init(&t->htim) != HAL_OK) {
            (void)pm_timer_release(pins->timer_index, cfg->hw_id);
            return PM_ERR_IO;
        }
        t->inited = 1u;
    }

    pwm_gpio_init(pins);
    if (pwm_channel_config(t, pins->channel, cfg->duty_permille) != PM_OK) {
        if (t->open_mask == 0u) {
            (void)HAL_TIM_Base_DeInit(&t->htim);
            t->inited = 0u;
        }
        (void)pm_timer_release(pins->timer_index, cfg->hw_id);
        return PM_ERR_IO;
    }
    if (HAL_TIM_PWM_Start(&t->htim, pins->channel) != HAL_OK) {
        if (t->open_mask == 0u) {
            (void)HAL_TIM_Base_DeInit(&t->htim);
            t->inited = 0u;
        }
        (void)pm_timer_release(pins->timer_index, cfg->hw_id);
        return PM_ERR_IO;
    }

    t->open_mask = (uint8_t)(t->open_mask | (1u << ci));
    ch->opened   = 1u;
    ch->enabled  = 1u;
    ch->ch_index = ci;
    ch->permille = cfg->duty_permille;

    *actual_hz = pwm_actual_hz(t);
    return PM_OK;
}

static void f1_pwm_close(void *ctx, pm_pwm_t *p)
{
    const pm_f1_pwm_ctx_t  *c = (const pm_f1_pwm_ctx_t *)ctx;
    const pm_f1_pwm_pins_t *pins;
    pm_f1_pwm_timer_t      *t;
    pm_f1_pwm_ch_t         *ch;

    if ((c == NULL) || (p == NULL) || (p->hw_id >= PM_F1_PWM_COUNT) ||
        (p->hw_id >= c->count)) {
        return;
    }

    ch = &s_pwm[p->hw_id];
    if (ch->opened == 0u) {
        return;
    }
    pins = &c->pins[p->hw_id];
    t    = &s_pwm_timer[pins->timer_index - PM_F1_TIMER_FIRST];

    (void)HAL_TIM_PWM_Stop(&t->htim, pins->channel);
    t->open_mask = (uint8_t)(t->open_mask & (uint8_t)~(1u << ch->ch_index));
    (void)pm_timer_release(pins->timer_index, p->hw_id);

    if (t->open_mask == 0u) {
        (void)HAL_TIM_Base_DeInit(&t->htim);
        t->inited   = 0u;
        t->freq_req = 0u;
        t->psc      = 0u;
        t->arr      = 0u;
    }

    ch->opened   = 0u;
    ch->enabled  = 0u;
    ch->ch_index = 0u;
    ch->permille = 0u;
}

static pm_err_t f1_pwm_set_freq(void *ctx, pm_pwm_t *p, uint32_t freq_hz,
                                uint32_t *actual_hz)
{
    const pm_f1_pwm_ctx_t  *c = (const pm_f1_pwm_ctx_t *)ctx;
    const pm_f1_pwm_pins_t *pins;
    pm_f1_pwm_timer_t      *t;
    pm_f1_pwm_ch_t         *ch;
    uint16_t                psc;
    uint16_t                arr;
    uint32_t                other;

    if ((c == NULL) || (p == NULL) || (actual_hz == NULL)) {
        return PM_ERR_NULL;
    }
    if ((p->hw_id >= PM_F1_PWM_COUNT) || (p->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }

    ch = &s_pwm[p->hw_id];
    if (ch->opened == 0u) {
        return PM_ERR_STATE;
    }
    pins = &c->pins[p->hw_id];
    t    = &s_pwm_timer[pins->timer_index - PM_F1_TIMER_FIRST];

    other = (uint32_t)(t->open_mask & (uint8_t)~(1u << ch->ch_index));
    if ((other != 0u) && (t->freq_req != freq_hz)) {
        /* Retiming the timer would silently change the sibling's period. */
        return PM_ERR_BUSY;
    }

    {
        pm_pwm_timing_t timing;
        pm_err_t        rc;

        rc = pm_pwm_timing_compute(f1_apb1_timer_clock(), freq_hz, &timing);
        if (rc != PM_OK) {
            return rc;
        }
        psc = timing.psc;
        arr = timing.arr;

        /* The occupation table must agree with the registers, including for
         * the sibling channels that share this time base. */
        rc = pm_timer_retime(pins->timer_index, p->hw_id, psc, arr);
        if (rc != PM_OK) {
            return rc;
        }
    }
    t->psc      = psc;
    t->arr      = arr;
    t->freq_req = freq_hz;

    __HAL_TIM_SET_PRESCALER(&t->htim, psc);
    __HAL_TIM_SET_AUTORELOAD(&t->htim, arr);
    t->htim.Instance->EGR = TIM_EGR_UG;   /* load PSC/ARR now */
    pwm_refresh_compare(t, pins->timer_index, c);

    *actual_hz = pwm_actual_hz(t);
    return PM_OK;
}

static pm_err_t f1_pwm_set_duty(void *ctx, pm_pwm_t *p, uint16_t permille)
{
    const pm_f1_pwm_ctx_t  *c = (const pm_f1_pwm_ctx_t *)ctx;
    const pm_f1_pwm_pins_t *pins;
    pm_f1_pwm_timer_t      *t;
    pm_f1_pwm_ch_t         *ch;

    if ((c == NULL) || (p == NULL)) {
        return PM_ERR_NULL;
    }
    if ((p->hw_id >= PM_F1_PWM_COUNT) || (p->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }

    ch = &s_pwm[p->hw_id];
    if (ch->opened == 0u) {
        return PM_ERR_STATE;
    }
    pins = &c->pins[p->hw_id];
    t    = &s_pwm_timer[pins->timer_index - PM_F1_TIMER_FIRST];

    __HAL_TIM_SET_COMPARE(&t->htim, pins->channel,
                          pm_pwm_compare_count(t->arr, permille));
    ch->permille = permille;
    return PM_OK;
}

static pm_err_t f1_pwm_enable(void *ctx, pm_pwm_t *p, bool on)
{
    const pm_f1_pwm_ctx_t  *c = (const pm_f1_pwm_ctx_t *)ctx;
    const pm_f1_pwm_pins_t *pins;
    pm_f1_pwm_timer_t      *t;
    pm_f1_pwm_ch_t         *ch;
    HAL_StatusTypeDef       st;

    if ((c == NULL) || (p == NULL)) {
        return PM_ERR_NULL;
    }
    if ((p->hw_id >= PM_F1_PWM_COUNT) || (p->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }

    ch = &s_pwm[p->hw_id];
    if (ch->opened == 0u) {
        return PM_ERR_STATE;
    }
    pins = &c->pins[p->hw_id];
    t    = &s_pwm_timer[pins->timer_index - PM_F1_TIMER_FIRST];

    st = on ? HAL_TIM_PWM_Start(&t->htim, pins->channel)
            : HAL_TIM_PWM_Stop(&t->htim, pins->channel);
    if (st != HAL_OK) {
        return PM_ERR_IO;
    }
    ch->enabled = on ? 1u : 0u;
    return PM_OK;
}

const pm_pwm_ops_t pm_f1_pwm_ops = {
    .open     = f1_pwm_open,
    .close    = f1_pwm_close,
    .set_freq = f1_pwm_set_freq,
    .set_duty = f1_pwm_set_duty,
    .enable   = f1_pwm_enable,
};

#endif /* PM_ENABLE_PWM */

#if defined(PM_ENABLE_TONE)
/* ------------------------------------------------------------------ TONE */
/*
 * Port implementation detail, not part of the public contract (section 17):
 *  - one update interrupt every 10 us, PSC derived from the APB1 timer clock;
 *  - period_ticks = 100000 / freq_hz;
 *  - duty_ticks   = period_ticks * permille / 1000, quantised to whole ticks.
 * At 72 MHz this is PSC = 719. The board-verified buzzer path is exactly this
 * shape (TIM3 update interrupt toggling PB9).
 */
#define PM_F1_TONE_TICK_HZ 100000u

typedef struct {
    uint8_t           opened;
    uint8_t           active;
    uint8_t           timer_index;
    TIM_HandleTypeDef htim;
    TIM_TypeDef      *inst;
    GPIO_TypeDef     *port;
    uint16_t          pin;
    uint16_t          period_ticks;
    uint16_t          duty_ticks;
    uint16_t          tick;
} pm_f1_tone_t;

static pm_f1_tone_t s_tone[PM_F1_TONE_COUNT];

static void tone_timer_clk_enable(TIM_TypeDef *inst)
{
    if (inst == TIM2) {
        __HAL_RCC_TIM2_CLK_ENABLE();
    } else if (inst == TIM3) {
        __HAL_RCC_TIM3_CLK_ENABLE();
    } else if (inst == TIM4) {
        __HAL_RCC_TIM4_CLK_ENABLE();
    }
}

static IRQn_Type tone_irqn(TIM_TypeDef *inst)
{
    if (inst == TIM2) {
        return TIM2_IRQn;
    }
    if (inst == TIM4) {
        return TIM4_IRQn;
    }
    return TIM3_IRQn;
}

#if defined(PM_ENABLE_PWM)
/* Called by the tone side: is this pin already driven by an open PWM channel? */
static bool pwm_uses_gpio(GPIO_TypeDef *port, uint16_t pin)
{
    uint8_t i;
    uint8_t n = (pm_f1_pwm_ctx.count < PM_F1_PWM_COUNT) ? pm_f1_pwm_ctx.count
                                                        : PM_F1_PWM_COUNT;

    for (i = 0u; i < n; i++) {
        const pm_f1_pwm_pins_t *pins = &pm_f1_pwm_ctx.pins[i];

        if ((s_pwm[i].opened != 0u) && (pins->port == port) &&
            (pins->pin == pin)) {
            return true;
        }
    }
    return false;
}

#if defined(PM_ENABLE_TONE)
/* Called by the PWM side: mirror of pwm_uses_gpio(). No channel on this board
 * shares PB9 with the tone any more, but boards that do must not be able to
 * steal the pin by opening PWM second. */
static bool tone_uses_gpio(GPIO_TypeDef *port, uint16_t pin)
{
    uint8_t i;

    for (i = 0u; i < PM_F1_TONE_COUNT; i++) {
        if ((s_tone[i].opened != 0u) && (s_tone[i].port == port) &&
            (s_tone[i].pin == pin)) {
            return true;
        }
    }
    return false;
}
#endif
#endif

static void tone_apply(pm_f1_tone_t *s, uint32_t freq_hz, uint16_t permille)
{
    uint32_t period = PM_F1_TONE_TICK_HZ / freq_hz;

    if (period == 0u) {
        period = 1u;
    }
    s->period_ticks = (uint16_t)period;      /* <= 1000 for freq >= 100 Hz */
    s->duty_ticks   = (uint16_t)((period * (uint32_t)permille) / 1000u);
    s->tick         = 0u;

    __HAL_TIM_SET_AUTORELOAD(&s->htim, period - 1u);
    s->htim.Instance->EGR = TIM_EGR_UG;      /* load ARR now */
}

/* Weak HAL hook: only the tone timer is periodic in this port. */
void pm_f1_tim_period_elapsed(TIM_HandleTypeDef *htim)
{
    uint8_t i;

    for (i = 0u; i < PM_F1_TONE_COUNT; i++) {
        pm_f1_tone_t *s = &s_tone[i];

        if ((s->active != 0u) && (s->inst == htim->Instance)) {
            s->tick++;
            if (s->tick >= s->period_ticks) {
                s->tick = 0u;
            }
            HAL_GPIO_WritePin(s->port, s->pin,
                              (s->tick < s->duty_ticks) ? GPIO_PIN_SET
                                                        : GPIO_PIN_RESET);
        }
    }
}

static void tone_irq(TIM_TypeDef *inst)
{
    uint8_t i;

    for (i = 0u; i < PM_F1_TONE_COUNT; i++) {
        if ((s_tone[i].opened != 0u) && (s_tone[i].inst == inst)) {
            HAL_TIM_IRQHandler(&s_tone[i].htim);
        }
    }
}

void pm_f1_tim2_irq(void)
{
    tone_irq(TIM2);
}

void pm_f1_tim3_irq(void)
{
    tone_irq(TIM3);
}

void pm_f1_tim4_irq(void)
{
    tone_irq(TIM4);
}

static pm_err_t f1_tone_open(void *ctx, pm_tone_t *t, const pm_tone_cfg_t *cfg)
{
    const pm_f1_tone_ctx_t  *c = (const pm_f1_tone_ctx_t *)ctx;
    const pm_f1_tone_pins_t *pins;
    pm_f1_tone_t            *s;
    pm_timer_claim_t         claim;
    uint32_t                 psc;
    uint32_t                 period;
    pm_err_t                 rc;

    if ((c == NULL) || (t == NULL) || (cfg == NULL)) {
        return PM_ERR_NULL;
    }
    if ((cfg->hw_id >= PM_F1_TONE_COUNT) || (cfg->hw_id >= c->count)) {
        return PM_ERR_RANGE;
    }

    s = &s_tone[cfg->hw_id];
    if (s->opened != 0u) {
        return PM_ERR_BUSY;
    }

    pins = &c->pins[cfg->hw_id];
    if ((pins->port == NULL) || (pins->pin == 0u) || (pins->inst == NULL)) {
        return PM_ERR_PARAM;
    }

#if defined(PM_ENABLE_PWM)
    if (pwm_uses_gpio(pins->port, pins->pin)) {
        return PM_ERR_CONFLICT;   /* the hardware PWM owns this pin */
    }
#endif

    psc = f1_apb1_timer_clock() / PM_F1_TONE_TICK_HZ;
    if ((psc == 0u) || (psc > 0x10000u)) {
        return PM_ERR_PARAM;
    }
    psc -= 1u;

    period = PM_F1_TONE_TICK_HZ / cfg->freq_hz;   /* 20 .. 1000 ticks */

    claim.hw_id    = pins->timer_index;
    claim.owner_id = cfg->hw_id;
    claim.role     = PM_TIMER_ROLE_TONE;
    claim.psc      = (uint16_t)psc;
    claim.arr      = (uint16_t)(period - 1u);
    claim.channels = 0u;

    rc = pm_timer_claim(&claim);
    if (rc != PM_OK) {
        return rc;
    }

    tone_timer_clk_enable(pins->inst);
    s->inst        = pins->inst;
    s->port        = pins->port;
    s->pin         = pins->pin;
    s->timer_index = pins->timer_index;

    s->htim.Instance               = pins->inst;
    s->htim.Init.Prescaler         = psc;
    s->htim.Init.CounterMode       = TIM_COUNTERMODE_UP;
    s->htim.Init.Period            = period - 1u;
    s->htim.Init.ClockDivision     = TIM_CLOCKDIVISION_DIV1;
    s->htim.Init.RepetitionCounter = 0u;
    s->htim.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;

    if (HAL_TIM_Base_Init(&s->htim) != HAL_OK) {
        (void)pm_timer_release(pins->timer_index, cfg->hw_id);
        return PM_ERR_IO;
    }
    s->opened = 1u;

    pm_f1_gpio_clock_enable(pins->port);
    {
        GPIO_InitTypeDef init;

        init.Pin   = pins->pin;
        init.Mode  = GPIO_MODE_OUTPUT_PP;
        init.Pull  = GPIO_NOPULL;
        init.Speed = GPIO_SPEED_FREQ_LOW;
        HAL_GPIO_Init(pins->port, &init);
    }
    HAL_GPIO_WritePin(pins->port, pins->pin, GPIO_PIN_RESET);

    HAL_NVIC_SetPriority(tone_irqn(pins->inst), PM_F1_TONE_IRQ_PRIORITY, 0u);
    HAL_NVIC_EnableIRQ(tone_irqn(pins->inst));

    tone_apply(s, cfg->freq_hz, cfg->duty_permille);
    if (HAL_TIM_Base_Start_IT(&s->htim) != HAL_OK) {
        HAL_NVIC_DisableIRQ(tone_irqn(pins->inst));
        (void)HAL_TIM_Base_DeInit(&s->htim);
        (void)pm_timer_release(pins->timer_index, cfg->hw_id);
        (void)memset(s, 0, sizeof(*s));
        return PM_ERR_IO;
    }
    s->active = 1u;
    return PM_OK;
}

static void f1_tone_close(void *ctx, pm_tone_t *t)
{
    const pm_f1_tone_ctx_t *c = (const pm_f1_tone_ctx_t *)ctx;
    pm_f1_tone_t *s;

    if ((c == NULL) || (t == NULL) || (t->hw_id >= PM_F1_TONE_COUNT) ||
        (t->hw_id >= c->count)) {
        return;
    }
    s = &s_tone[t->hw_id];
    if (s->opened == 0u) {
        return;
    }

    (void)HAL_TIM_Base_Stop_IT(&s->htim);
    HAL_NVIC_DisableIRQ(tone_irqn(s->inst));
    HAL_GPIO_WritePin(s->port, s->pin, GPIO_PIN_RESET);
    (void)HAL_TIM_Base_DeInit(&s->htim);
    (void)pm_timer_release(s->timer_index, t->hw_id);
    (void)memset(s, 0, sizeof(*s));
}

static pm_err_t f1_tone_set(void *ctx, pm_tone_t *t, uint32_t freq_hz,
                            uint16_t duty_permille)
{
    const pm_f1_tone_ctx_t *c = (const pm_f1_tone_ctx_t *)ctx;
    pm_f1_tone_t *s;

    if ((c == NULL) || (t == NULL) || (t->hw_id >= PM_F1_TONE_COUNT) ||
        (t->hw_id >= c->count)) {
        return PM_ERR_NULL;
    }
    s = &s_tone[t->hw_id];
    if (s->opened == 0u) {
        return PM_ERR_STATE;
    }

    tone_apply(s, freq_hz, duty_permille);
    if (s->active == 0u) {
        if (HAL_TIM_Base_Start_IT(&s->htim) != HAL_OK) {
            return PM_ERR_IO;
        }
        s->active = 1u;
    }
    return PM_OK;
}

static pm_err_t f1_tone_off(void *ctx, pm_tone_t *t)
{
    const pm_f1_tone_ctx_t *c = (const pm_f1_tone_ctx_t *)ctx;
    pm_f1_tone_t *s;

    if ((c == NULL) || (t == NULL) || (t->hw_id >= PM_F1_TONE_COUNT) ||
        (t->hw_id >= c->count)) {
        return PM_ERR_NULL;
    }
    s = &s_tone[t->hw_id];
    if (s->opened == 0u) {
        return PM_ERR_STATE;
    }

    (void)HAL_TIM_Base_Stop_IT(&s->htim);
    HAL_GPIO_WritePin(s->port, s->pin, GPIO_PIN_RESET);
    s->active = 0u;
    s->tick   = 0u;
    return PM_OK;
}

const pm_tone_ops_t pm_f1_tone_ops = {
    .open  = f1_tone_open,
    .close = f1_tone_close,
    .set   = f1_tone_set,
    .off   = f1_tone_off,
};

#endif /* PM_ENABLE_TONE */
