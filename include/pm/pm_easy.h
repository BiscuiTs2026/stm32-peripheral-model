/*
 * Optional C helpers for static UART storage and polling existing PM events.
 * Include the SPI, I2C or ADC public header when using its service adapter.
 */
#ifndef PM_EASY_H
#define PM_EASY_H

#include "pm_uart.h"

/* File scope. Buffer sizes and UART fields are validated by pm_uart_init(). */
#define PM_UART_DEF(name, rx_size_, tx_size_) \
    static pm_uart_t name; \
    static uint8_t name##_rx_storage[(rx_size_)]; \
    static uint8_t name##_tx_storage[(tx_size_)]

#define PM_UART_INIT(name, hw_id_, baud_) \
    pm_uart_init(&(name), &(pm_uart_cfg_t){ \
        .hw_id = (hw_id_), \
        .baudrate = (baud_), \
        .parity = PM_UART_PARITY_NONE, \
        .stop_bits = PM_UART_STOP_1, \
        .data_bits = 8u, \
        .rx_storage = name##_rx_storage, \
        .rx_size = (uint16_t)sizeof(name##_rx_storage), \
        .tx_storage = name##_tx_storage, \
        .tx_size = (uint16_t)sizeof(name##_tx_storage), \
    })

typedef bool (*pm_system_service_t)(void);

#ifndef PM_SYSTEM_MAX_SOURCES
#define PM_SYSTEM_MAX_SOURCES 8u
#endif

/* Each adapter defines a function at file scope that dispatches one event. */
#define PM_UART_SERVICE_DEF(name, callback, context) \
    static bool name##_pm_service(void) \
    { return pm_uart_poll(&(name), NULL, (callback), (context)); }

#define PM_SPI_SERVICE_DEF(name, callback, context) \
    static bool name##_pm_service(void) \
    { return pm_spi_poll(&(name), NULL, (callback), (context)); }

#define PM_I2C_SERVICE_DEF(name, callback, context) \
    static bool name##_pm_service(void) \
    { return pm_i2c_poll(&(name), NULL, (callback), (context)); }

#define PM_ADC_SERVICE_DEF(name, callback, context) \
    static bool name##_pm_service(void) \
    { return pm_adc_poll(&(name), NULL, (callback), (context)); }

#define PM_SERVICE(name) name##_pm_service

/*
 * Define once at file scope with one or more initialized event sources.
 * Poll from the main loop only. Callbacks must not reenter pm_system_poll().
 * A zero budget gives every source PM_EVTQ_DEPTH dispatch opportunities.
 * A true result means a limit was reached and another poll may be needed.
 * UART data stays in the RX ring until the application reads it.
 */
#define PM_SYSTEM_DEFINE(...) \
    static const pm_system_service_t s_pm_services[] = { __VA_ARGS__ }; \
    static unsigned s_pm_cursor; \
    static inline bool pm_system_poll(unsigned max_events, unsigned *dispatched) \
    { \
        const unsigned source_count = (unsigned)PM_ARRAY_SIZE(s_pm_services); \
        const unsigned budget = max_events ? max_events : source_count * PM_EVTQ_DEPTH; \
        unsigned total = 0u; \
        bool limited = false; \
        for (unsigned k = 0u; k < source_count && total < budget; ++k) { \
            const unsigned index = (s_pm_cursor + k) % source_count; \
            unsigned drained = 0u; \
            while (drained < PM_EVTQ_DEPTH && total < budget && s_pm_services[index]()) { \
                ++drained; \
                ++total; \
            } \
            limited = limited || drained == PM_EVTQ_DEPTH; \
        } \
        s_pm_cursor = (s_pm_cursor + 1u) % source_count; \
        if (dispatched != NULL) { \
            *dispatched = total; \
        } \
        return limited || total == budget; \
    } \
    PM_STATIC_ASSERT(PM_ARRAY_SIZE(s_pm_services) > 0u && \
                     PM_ARRAY_SIZE(s_pm_services) <= PM_SYSTEM_MAX_SOURCES, pm_system_source_count)

#endif /* PM_EASY_H */
