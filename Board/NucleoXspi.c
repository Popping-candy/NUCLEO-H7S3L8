#include "NucleoXspi.h"
#include "Port.h"

bool Nucleo_ConfigureXspi2Pins(bool recovery)
{
    static const Port_AlternatePinConfigType single[] = {
        {GPIO_PIN_PN1, 9U, PORT_PULL_UP, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PN2, 9U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PN3, 9U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PN6, 9U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
    };
    static const Port_AlternatePinConfigType extra[] = {
        {GPIO_PIN_PN4, 9U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PN5, 9U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PN8, 9U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PN9, 9U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PN10, 9U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PN11, 9U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
    };

    return recovery ? Port_ConfigureAlternate(extra, sizeof extra / sizeof extra[0])
                    : Port_ConfigureAlternate(single, sizeof single / sizeof single[0]);
}
