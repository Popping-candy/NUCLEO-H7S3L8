#include "Driver_Cfg.h"
#include "NucleoConsole.h"
#include "Port_Drv.h"
#include "Uart.h"

bool Nucleo_ConfigureVcpPins(void)
{
    static const Port_AlternatePinConfigType pins[] = {
        {BOARD_PIN_TX, 7U, PORT_PULL_UP, PORT_SPEED_LOW, PORT_OUTPUT_PUSH_PULL},
        {BOARD_PIN_RX, 7U, PORT_PULL_UP, PORT_SPEED_LOW, PORT_OUTPUT_PUSH_PULL}
    };
    return Port_DrvConfigureOwned(pins, sizeof pins / sizeof pins[0], PORT_VCP);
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
