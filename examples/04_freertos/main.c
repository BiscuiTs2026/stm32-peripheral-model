#include "pm_easy.h"
#include "pm_f1_interrupts.h"
#include "pm_i2c.h"
#include "pm_osal.h"
#include "pm_platform.h"
#include PM_F1_BOARD_HEADER

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"
#include <stdio.h>

#define SAMPLE_COUNT 20u
#define WORKER_STACK_WORDS 256u

typedef struct {
    unsigned successes;
    unsigned nacks;
    unsigned timeout_ms;
    unsigned stack_words;
} sample_report_t;

PM_UART_DEF(console, 32, 64);
static pm_i2c_t s_i2c;
static SemaphoreHandle_t s_bus_mutex;
static QueueHandle_t s_reports;
static StaticSemaphore_t s_mutex_storage;
static StaticQueue_t s_queue_storage;
static uint8_t s_report_buffer[2u * sizeof(sample_report_t)];
static StaticTask_t s_worker_tasks[2];
static StackType_t s_worker_stacks[2][WORKER_STACK_WORDS];
static unsigned s_worker_ids[] = { 0u, 1u };

static void report_line(const sample_report_t *report)
{
    char line[96];
    const int len = snprintf(line, sizeof(line),
                             "FreeRTOS I2C AHT20=%u NACK=%u timeout_ms=%u stack_words_free=%u\r\n",
                             report->successes, report->nacks, report->timeout_ms,
                             report->stack_words);

    if ((len > 0) && ((size_t)len < sizeof(line))) {
        (void)pm_uart_write(&console, (const uint8_t *)line, (size_t)len, NULL, 100u);
    }
}

static void sample_task(void *argument)
{
    const unsigned id = *(const unsigned *)argument;
    sample_report_t report = {0};
    unsigned iteration;
    uint8_t test_byte;
    uint32_t start;
    pm_err_t timed;

    /* Force an in-flight request to expire while only this task owns I2C1. */
    (void)xSemaphoreTake(s_bus_mutex, portMAX_DELAY);
    HAL_NVIC_DisableIRQ(I2C1_EV_IRQn);
    HAL_NVIC_DisableIRQ(I2C1_ER_IRQn);
    start = pm_osal_now_ms();
    timed = pm_i2c_read(&s_i2c, 0x38u, &test_byte, 1u, NULL, 5u);
    if (timed == PM_ERR_TIMEOUT) {
        report.timeout_ms = (unsigned)(pm_osal_now_ms() - start);
    }
    HAL_NVIC_EnableIRQ(I2C1_EV_IRQn);
    HAL_NVIC_EnableIRQ(I2C1_ER_IRQn);
    (void)pm_i2c_recover_bus(&s_i2c);
    (void)xSemaphoreGive(s_bus_mutex);

    for (iteration = 0u; iteration < SAMPLE_COUNT; ++iteration) {
        uint8_t data[6];
        size_t done;
        pm_err_t rc;

        (void)xSemaphoreTake(s_bus_mutex, portMAX_DELAY);
        rc = pm_i2c_read(&s_i2c, 0x38u, data, sizeof(data), &done, 100u);
        if ((rc == PM_OK) && (done == sizeof(data))) {
            ++report.successes;
        }
        rc = pm_i2c_read(&s_i2c, 0x70u, data, 1u, &done, 100u);
        if (rc == PM_ERR_NACK) {
            ++report.nacks;
        }
        if (id == 0u) {
            while (pm_i2c_poll(&s_i2c, NULL, NULL, NULL)) {}
        }
        (void)xSemaphoreGive(s_bus_mutex);
        vTaskDelay(1u);
    }

    report.stack_words = (unsigned)uxTaskGetStackHighWaterMark(NULL);
    (void)xQueueSend(s_reports, &report, portMAX_DELAY);
    if (id == 0u) {
        /* This task is the sole UART producer. */
        for (iteration = 0u; iteration < 2u; ++iteration) {
            (void)xQueueReceive(s_reports, &report, portMAX_DELAY);
            report_line(&report);
        }
        (void)xSemaphoreTake(s_bus_mutex, portMAX_DELAY);
        while (pm_i2c_poll(&s_i2c, NULL, NULL, NULL)) {}
        (void)xSemaphoreGive(s_bus_mutex);
    }
    for (;;) {
        vTaskSuspend(NULL);
    }
}

int main(void)
{
    const pm_i2c_cfg_t i2c_cfg = { .hw_id = BOARD_I2C_1, .clock_hz = 100000u };
    unsigned i;

    pm_platform_init();
    if ((PM_UART_INIT(console, BOARD_UART_DEBUG, 115200u) != PM_OK) ||
        (pm_i2c_init(&s_i2c, &i2c_cfg) != PM_OK) ||
        (pm_i2c_set_error_counting(&s_i2c, true) != PM_OK)) {
        for (;;) {}
    }
    s_bus_mutex = xSemaphoreCreateMutexStatic(&s_mutex_storage);
    s_reports = xQueueCreateStatic(2u, sizeof(sample_report_t), s_report_buffer,
                                  &s_queue_storage);
    if ((s_bus_mutex == NULL) || (s_reports == NULL)) {
        for (;;) {}
    }
    for (i = 0u; i < 2u; ++i) {
        (void)xTaskCreateStatic(sample_task, "AHT20", WORKER_STACK_WORDS,
                                &s_worker_ids[i], (UBaseType_t)(i + 1u),
                                s_worker_stacks[i], &s_worker_tasks[i]);
    }
    vTaskStartScheduler();
    for (;;) {}
}
