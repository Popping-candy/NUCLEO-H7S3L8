#include "NucleoConsole.h"
#include "Port.h"
#include "Uart.h"

bool Nucleo_ConfigureVcpPins(void)
{
    static const Port_AlternatePinConfigType pins[] = {
        {GPIO_PIN_PD8, 7U, PORT_PULL_UP, PORT_SPEED_LOW, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PD9, 7U, PORT_PULL_UP, PORT_SPEED_LOW, PORT_OUTPUT_PUSH_PULL}
    };
    return Port_ConfigureAlternate(pins, sizeof pins / sizeof pins[0]);
}

bool Nucleo_WriteText(const char *text)
{
    while (*text != '\0') {
        if (Uart_WriteByte((uint8)*text++, 10U) != UART_OK) {
            return false;
        }
    }
    return true;
}
