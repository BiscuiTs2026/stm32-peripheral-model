#include "app_pm.h"
#include "pm_easy.h"

static volatile uint32_t s_errors;
PM_UART_DEF(app_uart, 128, 256);

static void on_app_event(pm_uart_t *uart, const pm_evt_t *event, void *context)
{
    PM_UNUSED(uart);
    PM_UNUSED(context);
    if (event->id == PM_EVT_UART_ERROR) {
        ++s_errors;
    } else if (event->id == PM_EVT_UART_RX_DATA) {
        uint8_t buffer[32];
        size_t received;

        while ((pm_uart_read(uart, buffer, sizeof(buffer), &received) == PM_OK) &&
               (received != 0u)) {
            (void)pm_uart_write(uart, buffer, received, NULL, 20u);
        }
    }
}

PM_UART_SERVICE_DEF(app_uart, on_app_event, NULL)
PM_SYSTEM_DEFINE(PM_SERVICE(app_uart));

pm_err_t app_pm_init(uint8_t hw_id, uint32_t baud)
{
    return PM_UART_INIT(app_uart, hw_id, baud);
}

void app_pm_step(void)
{
    (void)pm_system_poll(0u, NULL);
}
