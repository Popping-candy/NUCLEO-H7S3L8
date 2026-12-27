#include "Driver_Cfg.h"
#include "Cdd_Lan8742.h"
#include "Mcu_Reg.h"
#include "Mcu.h"
#include "Port_Drv.h"
#include "Det.h"

#define RCC_AHB1ENR MCU_REG32(0x58024538U)
#define ETH_MACMDIOAR MCU_REG32(0x40028200U)
#define ETH_MACMDIODR MCU_REG32(0x40028204U)
#define MDIO_BUSY 1U
#define MDIO_READ (3U << 2U)
#define MDIO_DIV124 (5U << 8U)
#define PHY_ID 0x0007C130U
#define PHY_REV_MASK 0xFFFFFFF0U
#define LAN_MODULE_ID 0xF102U

static Cdd_Lan8742_Status phy;
static bool ready;

static bool ReadRegister(uint8 address, uint8 reg, uint16 *value)
{
    if (!Mcu_RegWait(&ETH_MACMDIOAR, MDIO_BUSY, 0U)) {
        return false;
    }
    ETH_MACMDIOAR = ((uint32)address << 21U) | ((uint32)reg << 16U) |
                    MDIO_DIV124 | MDIO_READ | MDIO_BUSY;
    if (!Mcu_RegWait(&ETH_MACMDIOAR, MDIO_BUSY, 0U)) {
        return false;
    }
    *value = (uint16)ETH_MACMDIODR;
    return true;
}

Std_ReturnType Cdd_Lan8742_Init(void)
{
    static const Port_AlternatePinConfigType pins[] = {
        {BOARD_PIN_MDC, 11U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {BOARD_PIN_MDIO, 11U, PORT_PULL_UP, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL}
    };
    uint32 hz = Mcu_GetClockInfo().ahbHz;
    ready = false;
    if (hz == 0U || hz > 300000000U || !Port_DrvConfigureOwned(pins, 2U, PORT_MDIO)) {
        return E_NOT_OK;
    }
    RCC_AHB1ENR |= 1U << 15U;
    (void)RCC_AHB1ENR;
    /* Clause 22 read-only discovery. Never reset or restart negotiation. */
    for (uint8 address = 0U; address < 32U; ++address) {
        uint16 high, low;
        if (!ReadRegister(address, 2U, &high) || !ReadRegister(address, 3U, &low)) {
            (void)Det_ReportRuntimeError(LAN_MODULE_ID, 0U, 0U, 1U);
            return E_NOT_OK;
        }
        uint32 id = ((uint32)high << 16U) | low;
        if ((id & PHY_REV_MASK) == PHY_ID) {
            phy.address = address;
            phy.id = id;
            ready = true;
            return E_OK;
        }
    }
    (void)Det_ReportRuntimeError(LAN_MODULE_ID, 0U, 0U, 2U);
    return E_NOT_OK;
}

Std_ReturnType Cdd_Lan8742_GetStatus(Cdd_Lan8742_Status *status)
{
    uint16 bsr;
    if (!ready || status == NULL) {
        (void)Det_ReportError(LAN_MODULE_ID, 0U, 1U, ready ? 1U : 2U);
        return E_NOT_OK;
    }
    /* Link-down is latched. Read twice for current link state. */
    if (!ReadRegister(phy.address, 1U, &bsr) || !ReadRegister(phy.address, 1U, &bsr) ||
        bsr == UINT16_MAX || bsr == 0U) {
        (void)Det_ReportRuntimeError(LAN_MODULE_ID, 0U, 1U, 1U);
        return E_NOT_OK;
    }
    phy.linkUp = (bsr & 4U) != 0U;
    phy.autoNegotiated = (bsr & 32U) != 0U;
    *status = phy;
    return E_OK;
}
