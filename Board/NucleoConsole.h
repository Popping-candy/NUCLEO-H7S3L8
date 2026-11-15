#ifndef NUCLEO_CONSOLE_H
#define NUCLEO_CONSOLE_H

#include <stdbool.h>

bool Nucleo_ConfigureVcpPins(void);
bool Nucleo_WriteText(const char *text);

#endif
