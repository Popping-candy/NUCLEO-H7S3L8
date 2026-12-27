#include "Cdd_Nor.h"
#include "Det.h"
#include "Mcal_Xip.h"
#include "Mcu.h"
#include "NucleoXspi.h"
#include "Port.h"
#include "Xspi.h"

#define REG(addr) (*(volatile const uint32 *)(addr))

bool Test_XipGuard(void)
{
    const Port_PinConfigType pin = {GPIO_PIN_PN1, PORT_PIN_IN, PORT_PULL_NONE, STD_LOW, FALSE};
    const Port_ConfigType config = {&pin, 1U};
    if (!Mcal_XipActive() || REG(0xE000ED08U) != BOARD_NOR_BASE + BOARD_APP_A_OFFSET + BOARD_IMAGE_HEADER_SIZE) {
        return false;
    }
    uint32 cfgr = REG(0x58024410U);
    uint32 clock = REG(0x5802444CU);
    uint32 moder = REG(0x58023400U);
    uint32 count = Det_GetCount();
    Port_Init(&config);
    return Det_GetCount() == count + 1U && !Nucleo_ConfigureXspi2Pins(false) &&
           Mcu_InitClock(MCU_CLOCK_HSI) == E_NOT_OK && Mcu_DistributePllClock() == E_NOT_OK &&
           !Mcu_EnableXspi2Clock() && Xspi_Init(24000000U) == XSPI_INVALID &&
           Cdd_Nor_Init() == CDD_NOR_NOT_READY && REG(0x58024410U) == cfgr &&
           REG(0x5802444CU) == clock && REG(0x58023400U) == moder;
}
