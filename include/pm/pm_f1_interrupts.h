/* Optional STM32F1 forwarding entry points for application-owned vectors
 * and HAL callbacks. Forward only PM-owned peripherals. */
#ifndef PM_F1_INTERRUPTS_H
#define PM_F1_INTERRUPTS_H

#include "stm32f1xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

void pm_f1_usart1_irq(void);
void pm_f1_usart2_irq(void);
void pm_f1_usart3_irq(void);
void pm_f1_uart_rx_complete(UART_HandleTypeDef *handle);
void pm_f1_uart_tx_complete(UART_HandleTypeDef *handle);
void pm_f1_uart_error(UART_HandleTypeDef *handle);

#if defined(PM_ENABLE_SPI)
void pm_f1_spi1_irq(void);
void pm_f1_spi2_irq(void);
void pm_f1_dma1_channel2_irq(void);
void pm_f1_dma1_channel3_irq(void);
void pm_f1_dma1_channel4_irq(void);
void pm_f1_dma1_channel5_irq(void);
void pm_f1_spi_tx_rx_complete(SPI_HandleTypeDef *handle);
void pm_f1_spi_error(SPI_HandleTypeDef *handle);
#endif

#if defined(PM_ENABLE_I2C)
void pm_f1_i2c1_ev_irq(void);
void pm_f1_i2c1_er_irq(void);
void pm_f1_i2c_master_tx_complete(I2C_HandleTypeDef *handle);
void pm_f1_i2c_master_rx_complete(I2C_HandleTypeDef *handle);
void pm_f1_i2c_error(I2C_HandleTypeDef *handle);
#endif

#if defined(PM_ENABLE_ADC)
void pm_f1_adc1_2_irq(void);
#endif
#if defined(PM_ENABLE_ADC_SCAN)
void pm_f1_dma1_channel1_irq(void);
#endif
#if defined(PM_ENABLE_ADC) || defined(PM_ENABLE_ADC_SCAN)
void pm_f1_adc_conversion_complete(ADC_HandleTypeDef *handle);
void pm_f1_adc_error(ADC_HandleTypeDef *handle);
#endif

#if defined(PM_ENABLE_TONE)
void pm_f1_tim2_irq(void);
void pm_f1_tim3_irq(void);
void pm_f1_tim4_irq(void);
void pm_f1_tim_period_elapsed(TIM_HandleTypeDef *handle);
#endif

#if defined(PM_ENABLE_ENCODER)
void pm_f1_exti9_5_irq(void);
#endif

#ifdef __cplusplus
}
#endif

#endif
