#include "pm_easy.h"
#include "pm_platform.h"
#ifndef PM_F1_BOARD_HEADER
#define PM_F1_BOARD_HEADER "board_f103c8.h"
#endif
#include PM_F1_BOARD_HEADER

static volatile uint32_t s_errors;
PM_UART_DEF(g_console, 256, 512);

static void on_console(pm_uart_t *uart, const pm_evt_t *event, void *context)
{
    uint8_t buffer[32];
    size_t received;
    PM_UNUSED(context);
    if (event->id == PM_EVT_UART_RX_DATA) {
        while (pm_uart_read(uart, buffer, sizeof(buffer), &received) == PM_OK && received > 0u) {
            (void)pm_uart_write(uart, buffer, received, NULL, PM_UART_TIMEOUT_NOW);
        }
    } else if (event->id == PM_EVT_UART_ERROR) {
        ++s_errors;
    }
}

PM_UART_SERVICE_DEF(g_console, on_console, NULL)
PM_SYSTEM_DEFINE(PM_SERVICE(g_console));

int main(void)
{
    pm_platform_init();
    if (PM_UART_INIT(g_console, BOARD_UART_DEBUG, 115200u) != PM_OK) {
        for (;;) { }
    }
    for (;;) {
        (void)pm_system_poll(0u, NULL);
    }
}
