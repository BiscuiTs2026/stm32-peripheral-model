#ifndef PM_CONFIG_H
#define PM_CONFIG_H

#ifdef PM_CONFIG_HEADER
#include PM_CONFIG_HEADER
#endif

#ifndef PM_EVTQ_DEPTH
#define PM_EVTQ_DEPTH 8u
#endif

#ifndef PM_F1_UART_IRQ_PRIORITY
#if defined(PM_OSAL_FREERTOS)
#define PM_F1_UART_IRQ_PRIORITY 5u
#else
#define PM_F1_UART_IRQ_PRIORITY 1u
#endif
#endif
#ifndef PM_F1_SPI_IRQ_PRIORITY
#define PM_F1_SPI_IRQ_PRIORITY 2u
#endif
#ifndef PM_F1_I2C_IRQ_PRIORITY
#if defined(PM_OSAL_FREERTOS)
#define PM_F1_I2C_IRQ_PRIORITY 5u
#else
#define PM_F1_I2C_IRQ_PRIORITY 2u
#endif
#endif
#ifndef PM_F1_ADC_IRQ_PRIORITY
#define PM_F1_ADC_IRQ_PRIORITY 2u
#endif
#ifndef PM_F1_TONE_IRQ_PRIORITY
#define PM_F1_TONE_IRQ_PRIORITY 2u
#endif
#ifndef PM_F1_ENCODER_IRQ_PRIORITY
#define PM_F1_ENCODER_IRQ_PRIORITY 2u
#endif

#endif
