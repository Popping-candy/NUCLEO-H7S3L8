#ifndef BOARD_DRIVERS_H
#define BOARD_DRIVERS_H
#include "Driver_Cfg.h"
#include "Mcu.h"
#include "Adc.h"
#include "Pwm.h"
#include "Spi.h"
#include "Wdg.h"

extern const Adc_ConfigType Board_AdcConfig;
extern const Pwm_ConfigType Board_PwmConfig;
extern const Wdg_ConfigType Board_WdgConfig;
extern const Spi_ConfigType Board_SpiConfig;

/* Use only with an external slave on D10-D13. Replaces the Port DIO table. */
Std_ReturnType Board_InitSpi1(void);
#endif
