#ifndef PORT_DRV_H
#define PORT_DRV_H

#include "Port.h"

bool Port_DrvInit(const Port_ConfigType *config);
bool Port_DrvSetDirection(Port_PinType pin, Port_PinDirectionType direction);
void Port_DrvRefreshDirection(void);

/* Dio 在 GPIO 临界区中读取这些掩码。调用方须先验证端口号。 */
uint16 Port_DrvConfiguredPins(uint8 port);
uint16 Port_DrvOutputPins(uint8 port);

/* These identifiers are private to the board port layer. */
typedef enum {
    PORT_FREE, PORT_PWM, PORT_ICU, PORT_SPI, PORT_I2C, PORT_VCP, PORT_ETH, PORT_MDIO
} Port_Owner;

bool Port_DrvConfigureOwned(const Port_AlternatePinConfigType *pins, uint16 count, Port_Owner owner);
bool Port_DrvReserve(const Port_PinType *pins, uint8 count, Port_Owner owner);
void Port_DrvRelease(Port_Owner owner);

#endif
