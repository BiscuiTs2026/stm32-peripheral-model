#include "pm_osal.h"
#include "pm_config.h"
#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "semphr.h"
#include "task.h"

#define PM_OSAL_WAIT_SLOTS 4u
#define PM_ENCODE_IRQ_PRIORITY(priority) ((priority) << (8u - __NVIC_PRIO_BITS))

PM_STATIC_ASSERT(configTICK_RATE_HZ == 1000u, pm_freertos_tick_is_1ms);
PM_STATIC_ASSERT(configSUPPORT_STATIC_ALLOCATION == 1, pm_freertos_static_storage);
PM_STATIC_ASSERT(PM_ENCODE_IRQ_PRIORITY(PM_F1_UART_IRQ_PRIORITY) >=
                 configMAX_SYSCALL_INTERRUPT_PRIORITY &&
                 PM_F1_UART_IRQ_PRIORITY < (1u << __NVIC_PRIO_BITS), pm_freertos_uart_irq_priority);
PM_STATIC_ASSERT(PM_ENCODE_IRQ_PRIORITY(PM_F1_I2C_IRQ_PRIORITY) >=
                 configMAX_SYSCALL_INTERRUPT_PRIORITY &&
                 PM_F1_I2C_IRQ_PRIORITY < (1u << __NVIC_PRIO_BITS), pm_freertos_i2c_irq_priority);

typedef struct {
    const void *volatile key;
    StaticSemaphore_t storage;
    SemaphoreHandle_t semaphore;
    bool reserved;
} pm_wait_slot_t;

static pm_wait_slot_t s_slots[PM_OSAL_WAIT_SLOTS];

void pm_osal_freertos_init(void)
{
    size_t i;

    for (i = 0u; i < PM_OSAL_WAIT_SLOTS; ++i) {
        s_slots[i].semaphore = xSemaphoreCreateBinaryStatic(&s_slots[i].storage);
    }
}

bool pm_osal_freertos_delay(uint32_t ms)
{
    const uint32_t start = pm_osal_now_ms();
    uint32_t elapsed;

    if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING) {
        return false;
    }
    while ((elapsed = (uint32_t)(pm_osal_now_ms() - start)) < ms) {
        const uint32_t remaining = ms - elapsed;
        const TickType_t ticks = (remaining >= portMAX_DELAY) ?
                                  portMAX_DELAY - 1u : (TickType_t)remaining;
        vTaskDelay(ticks);
    }
    return true;
}

pm_osal_wait_t pm_osal_wait_prepare(const void *key)
{
    pm_wait_slot_t *slot = NULL;
    pm_irq_state_t irq;
    size_t i;

    if (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING) {
        return NULL;
    }
    irq = pm_osal_critical_enter();
    for (i = 0u; i < PM_OSAL_WAIT_SLOTS; ++i) {
        if (!s_slots[i].reserved) {
            slot = &s_slots[i];
            slot->reserved = true;
            break;
        }
    }
    pm_osal_critical_exit(irq);
    if (slot != NULL) {
        /* Drain any already-delivered notification before publishing the key. */
        (void)xSemaphoreTake(slot->semaphore, 0u);
        slot->key = key;
    }
    return slot;
}

void pm_osal_wait_finish(pm_osal_wait_t wait)
{
    pm_wait_slot_t *slot = wait;

    if (slot != NULL) {
        const pm_irq_state_t irq = pm_osal_critical_enter();
        slot->key = NULL;
        slot->reserved = false;
        pm_osal_critical_exit(irq);
    }
}

void pm_osal_wait_event(pm_osal_wait_t wait, uint32_t remaining_ms)
{
    pm_wait_slot_t *slot = wait;

    if (slot == NULL) {
        pm_osal_delay_ms(1u);
    } else {
        const TickType_t ticks = (remaining_ms >= portMAX_DELAY) ?
                                  portMAX_DELAY - 1u : (TickType_t)remaining_ms;
        (void)xSemaphoreTake(slot->semaphore, ticks);
    }
}

void pm_osal_signal_from_isr(const void *key)
{
    BaseType_t woken = pdFALSE;
    size_t i;

    for (i = 0u; i < PM_OSAL_WAIT_SLOTS; ++i) {
        if (s_slots[i].key == key) {
            (void)xSemaphoreGiveFromISR(s_slots[i].semaphore, &woken);
        }
    }
    portYIELD_FROM_ISR(woken);
}
