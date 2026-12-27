#include "Port.h"

/* MB1737 B02 默认焊桥。仅初始化显式列出的引脚，保留 SWD、晶振和板载外设。 */
static const Port_PinConfigType defaultPins[] = {
    {PortConf_PortPin_LD1, PORT_PIN_OUT, PORT_PULL_NONE, STD_LOW, FALSE},
    {PortConf_PortPin_LD2, PORT_PIN_OUT, PORT_PULL_NONE, STD_LOW, FALSE},
    {PortConf_PortPin_LD3, PORT_PIN_OUT, PORT_PULL_NONE, STD_LOW, FALSE},
    {PortConf_PortPin_B2,  PORT_PIN_IN,  PORT_PULL_UP,   STD_LOW, FALSE}
};

const Port_ConfigType Port_Config = {
    defaultPins, sizeof defaultPins / sizeof defaultPins[0]
};
