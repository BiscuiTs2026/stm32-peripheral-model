/*
 * pm_port_mock.h - test controls for the mock port.
 */
#ifndef PM_PORT_MOCK_H
#define PM_PORT_MOCK_H

#include "pm_port.h"

#define MOCK_GPIO_COUNT 5u
#define MOCK_UART_COUNT 2u
#define MOCK_SPI_COUNT  2u
#define MOCK_I2C_COUNT  2u
#define MOCK_ADC_COUNT  1u
#define MOCK_ADC_CHANNELS 2u
#define MOCK_PWM_COUNT  3u
#define MOCK_TONE_COUNT 1u
#define MOCK_TRACK_COUNT 1u
#define MOCK_ENCODER_COUNT 1u
#define MOCK_RTC_COUNT  1u
#define MOCK_BKP_COUNT  1u
#define MOCK_BKP_REGS   10u
#define MOCK_TX_CAPTURE_SIZE 4096u
#define MOCK_SPI_CAPTURE_SIZE 256u
#define MOCK_I2C_CAPTURE_SIZE 256u

void            mock_reset(void);

int             mock_gpio_is_configured(uint16_t id);
pm_gpio_level_t mock_gpio_level(uint16_t id);

int             mock_uart_is_open(uint8_t hw_id);
size_t          mock_uart_tx_len(void);
const uint8_t  *mock_uart_tx_data(void);

/* SPI: start() captures the TX bytes. The test then decides what the "ISR"
 * does: complete the transfer (loopback into RX) or raise an error. */
int             mock_spi_is_open(uint8_t hw_id);
int             mock_spi_uses_dma(uint8_t hw_id);
size_t          mock_spi_capture_len(uint8_t hw_id);
const uint8_t  *mock_spi_capture(uint8_t hw_id);
void            mock_spi_set_auto_complete(uint8_t hw_id, int on);
void            mock_spi_set_fail(uint8_t hw_id, int on);
void            mock_spi_set_progress(uint8_t hw_id, uint16_t bytes);
void            mock_spi_complete(uint8_t hw_id);

/* I2C: start_*() captures the write phase; a read phase is filled with
 * 0xC0, 0xC1, ... when it completes. */
int             mock_i2c_is_open(uint8_t hw_id);
int             mock_i2c_last_addr(uint8_t hw_id);
size_t          mock_i2c_capture_len(uint8_t hw_id);
const uint8_t  *mock_i2c_capture(uint8_t hw_id);
void            mock_i2c_set_auto_complete(uint8_t hw_id, int on);
void            mock_i2c_set_fail(uint8_t hw_id, int on);
void            mock_i2c_set_fail_mask(uint8_t hw_id, uint16_t mask);
void            mock_i2c_set_progress(uint8_t hw_id, uint16_t bytes);
void            mock_i2c_complete(uint8_t hw_id);

/* ADC: start() either fails, completes immediately with the configured raw
 * value, or leaves the conversion in flight for mock_adc_complete(). */
int             mock_adc_is_open(uint8_t hw_id);
int             mock_adc_last_channel(uint8_t hw_id);
void            mock_adc_set_value(uint16_t raw);
void            mock_adc_set_auto_complete(int on);
void            mock_adc_set_fail(int on);
void            mock_adc_complete(void);

/* ADC scan: start() completes with the configured rank array, or fails, or
 * stays in flight for mock_adc_scan_complete(). */
int             mock_adc_scan_is_open(uint8_t hw_id);
void            mock_adc_scan_set_values(const uint16_t *values, uint8_t count);
void            mock_adc_scan_set_auto_complete(int on);
void            mock_adc_scan_set_fail(int on);
void            mock_adc_scan_complete(void);

/* PWM: the mock records what the model asked for and reports the requested
 * frequency as the effective one. */
int             mock_pwm_is_open(uint8_t hw_id);
uint32_t        mock_pwm_frequency(uint8_t hw_id);
uint16_t        mock_pwm_duty(uint8_t hw_id);
int             mock_pwm_is_enabled(uint8_t hw_id);
/* Declare one PWM channel as sharing its pin with tone channel 0, so the
 * "one pin, one backend" rule can be exercised (0xFF cancels). */
void            mock_pwm_share_tone_pin(uint8_t pwm_id);

/* Tone: the mock records the last parameters and whether the tick is on. */
int             mock_tone_is_open(uint8_t hw_id);
int             mock_tone_is_active(uint8_t hw_id);
uint32_t        mock_tone_frequency(uint8_t hw_id);
uint16_t        mock_tone_duty(uint8_t hw_id);

/* Track: set the level the next read returns. */
void            mock_track_set_level(uint8_t hw_id, pm_gpio_level_t level);
int             mock_track_is_open(uint8_t hw_id);

/* Encoder: the AB state the port reports at open. Edges are injected with
 * pm_encoder_hw_edge() directly by the test. The optional button is polled. */
void            mock_encoder_set_initial_ab(uint8_t hw_id, uint8_t ab);
void            mock_encoder_set_button(uint8_t hw_id, int pressed);
int             mock_encoder_is_open(uint8_t hw_id);

/* RTC: the mock is a plain seconds counter. `running` models the backup
 * domain surviving a reset; a cold domain makes the core seed the fallback. */
int             mock_rtc_is_open(uint8_t hw_id);
int             mock_rtc_is_running(uint8_t hw_id);
void            mock_rtc_set_running(uint8_t hw_id, int running);
uint32_t        mock_rtc_seconds(uint8_t hw_id);
void            mock_rtc_advance(uint8_t hw_id, uint32_t seconds);

/* BKP: 10 x 16-bit registers, zero after mock_reset(). */
int             mock_bkp_is_open(uint8_t hw_id);
uint16_t        mock_bkp_value(uint8_t hw_id, uint8_t index);

#endif /* PM_PORT_MOCK_H */
