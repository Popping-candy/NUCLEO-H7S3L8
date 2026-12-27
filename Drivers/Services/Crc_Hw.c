#include "Crc.h"
#include "Mcu_Reg.h"
#include "SchM.h"

#define CRC_CLOCK MCU_REG32(0x58024540U)
#define CRC_GATE (1U << 19U)
#define CRC_DR MCU_REG32(0x58024C00U)
#define CRC_BYTE (*(volatile uint8 *)0x58024C00U)
#define CRC_CTRL MCU_REG32(0x58024C08U)
#define CRC_INIT MCU_REG32(0x58024C10U)
#define CRC_POL MCU_REG32(0x58024C14U)
#define CRC_REV_BYTE (1U << 5U)
#define CRC_REV_OUT (1U << 7U)
#define CRC_RESET 1U

Std_ReturnType Crc_CalculateHardware32(Crc_PolynomialType polynomial, const uint8 *data,
                                       uint32 length, uint32 start, boolean first, uint32 *result)
{
    if ((uint32)polynomial > CRC_AUTOSAR_P4 || (length != 0U && data == NULL) ||
        result == NULL || first > TRUE) {
        return E_NOT_OK;
    }
    /* An enabled gate denotes an existing owner. Let the caller use the SW service. */
    uint32 key = SchM_Enter();
    if ((CRC_CLOCK & CRC_GATE) != 0U) {
        SchM_Exit(key);
        return E_NOT_OK;
    }
    CRC_CLOCK |= CRC_GATE;
    (void)CRC_CLOCK;
    SchM_Exit(key);

    uint32 initial = first ? UINT32_MAX : ~start;
    __asm volatile ("rbit %0, %1" : "=r"(initial) : "r"(initial));
    CRC_CTRL = CRC_REV_BYTE | CRC_REV_OUT;
    CRC_POL = polynomial == CRC_IEEE ? 0x04C11DB7U : 0xF4ACFB13U;
    CRC_INIT = initial;
    CRC_CTRL = CRC_REV_BYTE | CRC_REV_OUT | CRC_RESET;
    (void)CRC_CTRL;
    for (uint32 i = 0U; i < length; ++i) {
        CRC_BYTE = data[i];
    }
    uint32 value = ~CRC_DR;
    key = SchM_Enter();
    CRC_CLOCK &= ~CRC_GATE;
    SchM_Exit(key);
    *result = value;
    return E_OK;
}
