#include <stddef.h>
#include "Port.h"
#include "Port_Drv.h"
#include "Det.h"

static bool initialized;

bool Port_TryInit(const Port_ConfigType *ConfigPtr)
{
    if (!Port_DrvInit(ConfigPtr)) {
        (void)Det_ReportError(PORT_MODULE_ID, 0U, 0U, 0x0CU);
        return false;
    }
    initialized = true;
    return true;
}

void Port_Init(const Port_ConfigType *ConfigPtr)
{
    (void)Port_TryInit(ConfigPtr);
}

void Port_SetPinDirection(Port_PinType pin, Port_PinDirectionType direction)
{
    if (!initialized) {
        (void)Det_ReportError(PORT_MODULE_ID, 0U, 1U, 0x0FU);
    } else if (!Gpio_PinExists(pin) || (uint32)direction > PORT_PIN_OUT ||
               (Port_DrvConfiguredPins(Gpio_PinPort(pin)) & Gpio_PinBit(pin)) == 0U) {
        (void)Det_ReportError(PORT_MODULE_ID, 0U, 1U, 0x0AU);
    } else if (!Port_DrvSetDirection(pin, direction)) {
        (void)Det_ReportError(PORT_MODULE_ID, 0U, 1U, 0x0BU);
    }
}

void Port_RefreshPortDirection(void)
{
    if (initialized) {
        Port_DrvRefreshDirection();
    } else {
        (void)Det_ReportError(PORT_MODULE_ID, 0U, 2U, 0x0FU);
    }
}

void Port_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo != NULL) {
        *versioninfo = (Std_VersionInfoType){0U, PORT_MODULE_ID, 1U, 0U, 0U};
    } else {
        (void)Det_ReportError(PORT_MODULE_ID, 0U, 3U, 0x10U);
    }
}

bool Port_ConfigureAlternate(const Port_AlternatePinConfigType *pins, uint16 count)
{
    return Port_DrvConfigureOwned(pins, count, PORT_FREE);
}
