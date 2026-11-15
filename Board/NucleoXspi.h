#ifndef NUCLEO_XSPI_H
#define NUCLEO_XSPI_H

#include <stdbool.h>

/* GPIO N 的板载走线。首次布线用单线，扩展布线仅用于恢复 Octal DTR 协议。 */
bool Nucleo_ConfigureXspi2Pins(bool recovery);

#endif
