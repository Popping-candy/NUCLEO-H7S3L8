#include "Board_Drivers.h"

const Mcu_ConfigType Mcu_Config = { .clockMask = 7U, .ramDefault = {0U, 0xA5U} };
const Adc_ConfigType Board_AdcConfig = {NULL, BOARD_ADC_TRIGGER_US};
const Pwm_ConfigType Board_PwmConfig = {BOARD_PWM_PERIOD, BOARD_PWM_DUTY, NULL};
const Wdg_ConfigType Board_WdgConfig = {
    WDGIF_SLOW_MODE, BOARD_WDG_INITIAL, BOARD_WDG_FAST, BOARD_WDG_SLOW
};
