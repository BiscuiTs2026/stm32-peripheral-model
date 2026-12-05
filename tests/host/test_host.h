#ifndef PM_TEST_HOST_H
#define PM_TEST_HOST_H

#include <stdio.h>
#include <string.h>

#include "pm_err.h"
#include "pm_ringbuf.h"
#include "pm_event.h"
#include "pm_gpio.h"
#include "pm_easy.h"
#include "pm_uart.h"
#if defined(PM_ENABLE_SPI)
#include "pm_spi.h"
#endif
#if defined(PM_ENABLE_I2C)
#include "pm_i2c.h"
#endif
#if defined(PM_ENABLE_ADC)
#include "pm_adc.h"
#endif
#if defined(PM_ENABLE_ADC_SCAN)
#include "pm_adc_scan.h"
#endif
#if defined(PM_ENABLE_PWM)
#include "pm_pwm.h"
#endif
#if defined(PM_ENABLE_TONE)
#include "pm_tone.h"
#endif
#if defined(PM_ENABLE_TRACK)
#include "pm_track.h"
#endif
#if defined(PM_ENABLE_ENCODER)
#include "pm_encoder.h"
#endif
#if defined(PM_ENABLE_RELAY)
#include "pm_relay.h"
#endif
#if defined(PM_ENABLE_MOTOR)
#include "pm_motor.h"
#endif
#if defined(PM_ENABLE_SERVO)
#include "pm_servo.h"
#endif
#if defined(PM_ENABLE_RTC)
#include "pm_rtc.h"
#endif
#if defined(PM_ENABLE_BKP)
#include "pm_bkp.h"
#endif
#include "pm_time.h"
#include "pm_timer.h"
#include "pm_port_mock.h"

void host_time_advance(uint32_t ms);
void host_time_reset(void);

void pm_test_check(bool result, const char *file, int line, const char *expr);
#define CHECK(cond) pm_test_check((cond), __FILE__, __LINE__, #cond)

void test_host_containers(void);
void test_host_uart(void);
void test_host_spi(void);
void test_host_i2c(void);
void test_host_adc(void);
void test_host_timers(void);
void test_host_actuators(void);
void test_host_time(void);

#endif
