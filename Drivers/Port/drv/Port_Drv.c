#include "Mcal_Xip.h"
#include "Port_Drv.h"
#include "Gpio_Reg.h"

static uint8 owners[GPIO_PORT_SLOTS * 16U];
static uint16 heldDio;

static bool Port_Available(Port_PinType pin, Port_Owner owner)
{
    return pin != GPIO_PIN_PA13 && pin != GPIO_PIN_PA14 && Gpio_PinExists(pin) &&
           (owners[pin] == PORT_FREE || owners[pin] == owner);
}

static uint16 configuredPins[GPIO_PORT_SLOTS];
static uint16 changeablePins[GPIO_PORT_SLOTS];
static uint16 outputPins[GPIO_PORT_SLOTS];

bool Port_DrvInit(const Port_ConfigType *config)
{
    if (heldDio != 0U || config == NULL || config->pins == NULL || config->count == 0U || config->count > GPIO_PIN_COUNT) {
        return false;
    }

    uint16 selected[GPIO_PORT_SLOTS] = {0};
    uint16 changeable[GPIO_PORT_SLOTS] = {0};
    uint16 outputs[GPIO_PORT_SLOTS] = {0};

    /* 先校验整张配置表，确保无效条目不会导致 GPIO 只改了一半。 */
    for (uint16 i = 0U; i < config->count; ++i) {
        const Port_PinConfigType *pin = &config->pins[i];
        if (!Port_Available(pin->pin, PORT_FREE) ||
            (Gpio_PinPort(pin->pin) == GPIO_PORT_N && Mcal_XipActive()) ||
            pin->directionChangeable > TRUE ||
            (pin->direction != PORT_PIN_IN && pin->direction != PORT_PIN_OUT) ||
            (unsigned int)pin->pull > PORT_PULL_DOWN ||
            (pin->direction == PORT_PIN_OUT && pin->initialLevel > STD_HIGH)) {
            return false;
        }

        const uint8 port = Gpio_PinPort(pin->pin);
        const uint16 bit = Gpio_PinBit(pin->pin);
        if ((selected[port] & bit) != 0U) {
            return false;
        }
        selected[port] |= bit;
        if (pin->directionChangeable == TRUE) {
            changeable[port] |= bit;
        }
        if (pin->direction == PORT_PIN_OUT) {
            outputs[port] |= bit;
        }
    }

    const uint32 lock = Gpio_RegLock();
    for (uint8 port = 0U; port < GPIO_PORT_SLOTS; ++port) {
        if (selected[port] != 0U) {
            Gpio_RegEnableClock(port);
        }
    }
    for (uint16 i = 0U; i < config->count; ++i) {
        const Port_PinConfigType *pin = &config->pins[i];
        Gpio_RegConfigure(Gpio_PinPort(pin->pin), Gpio_PinIndex(pin->pin),
                          pin->direction == PORT_PIN_OUT, (uint8)pin->pull,
                          pin->initialLevel == STD_HIGH);
    }
    for (uint8 port = 0U; port < GPIO_PORT_SLOTS; ++port) {
        configuredPins[port] = selected[port];
        outputPins[port] = outputs[port];
        changeablePins[port] = changeable[port];
    }
    Gpio_RegUnlock(lock);
    return true;
}

bool Port_DrvSetDirection(Port_PinType pin, Port_PinDirectionType direction)
{
    if (!Gpio_PinExists(pin) || (uint32)direction > PORT_PIN_OUT) {
        return false;
    }
    uint8 port = Gpio_PinPort(pin);
    uint16 bit = Gpio_PinBit(pin);
    uint32 key = Gpio_RegLock();
    bool allowed = owners[pin] == PORT_FREE && (changeablePins[port] & bit) != 0U && Gpio_RegClockEnabled(port);
    if (allowed) {
        if (direction == PORT_PIN_OUT) {
            outputPins[port] |= bit;
        } else {
            outputPins[port] &= (uint16)~bit;
        }
        Gpio_RegSetDirection(port, Gpio_PinIndex(pin), direction == PORT_PIN_OUT);
    }
    Gpio_RegUnlock(key);
    return allowed;
}

void Port_DrvRefreshDirection(void)
{
    const uint32 lock = Gpio_RegLock();
    for (uint8 port = 0U; port < GPIO_PORT_SLOTS; ++port) {
        if (configuredPins[port] == 0U || !Gpio_RegClockEnabled(port)) {
            continue;
        }
        for (uint8 pin = 0U; pin < 16U; ++pin) {
            const uint16 bit = (uint16)(1UL << pin);
            if ((configuredPins[port] & bit) != 0U && (changeablePins[port] & bit) == 0U) {
                /* 刷新只恢复 MODER，不重置输出电平或上下拉。 */
                Gpio_RegSetDirection(port, pin, (outputPins[port] & bit) != 0U);
            }
        }
    }
    Gpio_RegUnlock(lock);
}

uint16 Port_DrvConfiguredPins(uint8 port)
{
    return configuredPins[port];
}

uint16 Port_DrvOutputPins(uint8 port)
{
    return outputPins[port];
}

bool Port_DrvConfigureOwned(const Port_AlternatePinConfigType *pins, uint16 count, Port_Owner owner)
{
    if (pins == NULL || count == 0U || count > GPIO_PIN_COUNT) {
        return false;
    }

    uint16 selected[GPIO_PORT_SLOTS] = {0};
    for (uint16 i = 0U; i < count; ++i) {
        const Port_AlternatePinConfigType *pin = &pins[i];
        if (!Port_Available(pin->pin, owner) ||
            (Gpio_PinPort(pin->pin) == GPIO_PORT_N && Mcal_XipActive()) || pin->alternateFunction > 15U ||
            (unsigned int)pin->pull > PORT_PULL_DOWN ||
            (unsigned int)pin->speed > PORT_SPEED_VERY_HIGH ||
            (unsigned int)pin->outputType > PORT_OUTPUT_OPEN_DRAIN) {
            return false;
        }

        const uint8 port = Gpio_PinPort(pin->pin);
        const uint16 bit = Gpio_PinBit(pin->pin);
        if ((selected[port] & bit) != 0U) {
            return false;
        }
        selected[port] |= bit;
    }

    const uint32 lock = Gpio_RegLock();
    for (uint8 port = 0U; port < GPIO_PORT_SLOTS; ++port) {
        if (selected[port] != 0U) {
            Gpio_RegEnableClock(port);
            /* 复用引脚交给外设，Dio 和方向刷新都跳过它们。 */
            configuredPins[port] &= (uint16)~selected[port];
            outputPins[port] &= (uint16)~selected[port];
            changeablePins[port] &= (uint16)~selected[port];
        }
    }
    for (uint16 i = 0U; i < count; ++i) {
        const Port_AlternatePinConfigType *pin = &pins[i];
        owners[pin->pin] = (uint8)owner;
        Gpio_RegConfigureAlternate(Gpio_PinPort(pin->pin), Gpio_PinIndex(pin->pin),
                                   pin->alternateFunction, (uint8)pin->pull, (uint8)pin->speed,
                                   pin->outputType == PORT_OUTPUT_OPEN_DRAIN);
    }
    Gpio_RegUnlock(lock);
    return true;
}

/* Mutations are restricted to serialized initialization and deinitialization
 * in the foreground. GPIO registers and their software masks move together. */
bool Port_DrvReserve(const Port_PinType *pins, uint8 count, Port_Owner owner)
{
    if (pins == NULL || count == 0U || owner == PORT_FREE) { return false; }
    uint32 key = Gpio_RegLock();
    for (uint8 i = 0U; i < count; ++i) {
        if (!Port_Available(pins[i], owner) ||
            (owner == PORT_ICU && ((configuredPins[Gpio_PinPort(pins[i])] &
             (uint16)~outputPins[Gpio_PinPort(pins[i])] & Gpio_PinBit(pins[i])) == 0U))) {
            Gpio_RegUnlock(key);
            return false;
        }
    }
    for (uint8 i = 0U; i < count; ++i) {
        Port_PinType pin = pins[i];
        if (owners[pin] == PORT_FREE && (configuredPins[Gpio_PinPort(pin)] & Gpio_PinBit(pin)) != 0U) {
            ++heldDio;
        }
        owners[pin] = (uint8)owner;
    }
    Gpio_RegUnlock(key);
    return true;
}

void Port_DrvRelease(Port_Owner owner)
{
    if (owner == PORT_FREE) { return; }
    uint32 key = Gpio_RegLock();
    for (uint16 pin = 0U; pin < GPIO_PORT_SLOTS * 16U; ++pin) {
        if (owners[pin] == owner) {
            if ((configuredPins[Gpio_PinPort(pin)] & Gpio_PinBit(pin)) != 0U) { --heldDio; }
            owners[pin] = PORT_FREE;
        }
    }
    Gpio_RegUnlock(key);
}
