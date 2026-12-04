#include "board_f103c8.h"

_Static_assert(BOARD_GPIO_LED_BLUE == 0 && BOARD_GPIO_LED_GREEN == 1 &&
               BOARD_GPIO_LED_RED == 2 && BOARD_GPIO_KEY1 == 3 &&
               BOARD_GPIO_KEY2 == 4 && BOARD_GPIO_COUNT == 5, "GPIO ID drift");
_Static_assert(BOARD_UART_DEBUG == 1 && BOARD_UART_COUNT == 3, "UART ID drift");
_Static_assert(BOARD_SPI_1 == 0 && BOARD_SPI_2 == 1 && BOARD_SPI_COUNT == 2, "SPI ID drift");
_Static_assert(BOARD_I2C_1 == 0 && BOARD_I2C_COUNT == 1, "I2C ID drift");
_Static_assert(BOARD_ADC_NTC == 0 && BOARD_ADC_POT == 1 && BOARD_ADC_COUNT == 2, "ADC ID drift");
_Static_assert(BOARD_PWM_MOTOR_A == 0 && BOARD_PWM_MOTOR_B == 1 &&
               BOARD_PWM_SERVO == 2 && BOARD_PWM_COUNT == 3, "PWM ID drift");
_Static_assert(BOARD_TIM_2 == 2 && BOARD_TIM_3 == 3 && BOARD_TIM_4 == 4,
               "TIM values must match timer numbers");
_Static_assert(BOARD_TONE_BUZZER == 0 && BOARD_TONE_COUNT == 1, "Tone ID drift");
_Static_assert(BOARD_TRACK_LEFT == 0 && BOARD_TRACK_COUNT == 1, "Track ID drift");
_Static_assert(BOARD_ENCODER_LEFT == 0 && BOARD_ENCODER_COUNT == 1, "Encoder ID drift");
