/*
 * pm_osal.h - the only time / concurrency primitives the upper layers may use.
 *
 * Contract:
 *  - No upper layer may call SysTick, NVIC, or RTOS APIs directly.
 *  - The tick is a free-running 32-bit millisecond counter. It wraps every
 *    ~49.7 days; all comparisons must use unsigned subtraction
 *    (now - start), never "now > start".
 *  - Critical sections are nestable and must be balanced. The returned state
 *    is opaque to callers.
 *  - None of these functions may be called from an ISR except
 *    pm_osal_tick_inc(), which is ISR-only.
 */
#ifndef PM_OSAL_H
#define PM_OSAL_H

#include "pm_common.h"
#include "pm_err.h"

/* Opaque saved interrupt state. */
typedef uint32_t pm_irq_state_t;

/* Must be called once after the platform clock and tick are running. */
pm_err_t pm_osal_init(void);

/* Milliseconds since pm_osal_init(). ISR-safe. */
uint32_t pm_osal_now_ms(void);

/* Busy-wait delay. Not allowed in an ISR. */
void pm_osal_delay_ms(uint32_t ms);

/* Nestable critical section. Not allowed in an ISR. */
pm_irq_state_t pm_osal_critical_enter(void);
void           pm_osal_critical_exit(pm_irq_state_t state);

/* Called by the platform tick ISR exactly once per millisecond. */
void pm_osal_tick_inc(void);

/* A blocking operation registers a waiter for a peripheral object before
 * checking its status, and finishes before returning. The completion/error
 * ISR signals the object key. Wait falls back to a one-ms delay if needed. */
typedef void *pm_osal_wait_t;
#if defined(PM_OSAL_FREERTOS)
pm_osal_wait_t pm_osal_wait_prepare(const void *key);
void pm_osal_wait_finish(pm_osal_wait_t wait);
void pm_osal_wait_event(pm_osal_wait_t wait, uint32_t remaining_ms);
void pm_osal_signal_from_isr(const void *key);
#else
static inline pm_osal_wait_t pm_osal_wait_prepare(const void *key)
{
    PM_UNUSED(key);
    return NULL;
}
static inline void pm_osal_wait_finish(pm_osal_wait_t wait)
{
    PM_UNUSED(wait);
}
static inline void pm_osal_wait_event(pm_osal_wait_t wait, uint32_t remaining_ms)
{
    PM_UNUSED(wait);
    PM_UNUSED(remaining_ms);
    pm_osal_delay_ms(1u);
}
static inline void pm_osal_signal_from_isr(const void *key)
{
    PM_UNUSED(key);
}
#endif

#endif /* PM_OSAL_H */
