#include <stddef.h>
#include "Delay.h"
#include "Mcu.h"
#include "Xspi_Drv.h"
#include "Xspi_Reg.h"

static bool ready;
static bool mapped;

static Xspi_ResultType Xspi_Wait(uint32 set, uint32 clear, bool checkError)
{
    uint32 start, now;
    const uint32 timeout = SystemCoreClock / 10U;
    if (timeout == 0U || !Delay_GetCycleCount(&start)) {
        return XSPI_TIMEOUT;
    }
    do {
        const uint32 status = XSPI2_SR;
        if (checkError && (status & XSPI_ERROR) != 0U) {
            return XSPI_TRANSFER_ERROR;
        }
        if ((set == 0U || (status & set) != 0U) && (status & clear) == 0U) {
            return XSPI_OK;
        }
    } while (Delay_GetCycleCount(&now) && (uint32)(now - start) < timeout);
    return XSPI_TIMEOUT;
}

Xspi_ResultType Xspi_DrvInit(uint32 limitHz)
{
    if (mapped) {
        return XSPI_INVALID;
    }
    ready = false;
    if (limitHz == 0U || !Mcu_EnableXspi2Clock()) {
        return XSPI_INVALID;
    }
    const uint32 hz = Mcu_GetXspi2ClockHz();
    const uint32 div = hz / limitHz + (hz % limitHz != 0U ? 1U : 0U);
    if (div == 0U || div > 256U) {
        return XSPI_INVALID;
    }
    /* XSPI2 直连 IO Port 2，片选强制走 NCS1。DCR1.DEVSIZE = log2(32 MiB) - 1。 */
    XSPIM_CR = XSPIM_NCS_OVERRIDE;
    XSPI2_DCR1 = XSPI_MACRONIX | (24U << XSPI_DSIZE_SHIFT) | (3U << XSPI_CSHT_SHIFT);
    XSPI2_DCR2 = div - 1U;
    XSPI2_FCR = XSPI_CLEAR_FLAGS;
    XSPI2_CR = XSPI_ENABLE;
    ready = true;
    return XSPI_OK;
}

Xspi_ResultType Xspi_DrvTransfer(const Xspi_CommandType *command, uint8 *rx,
                                const uint8 *tx, uint32 size)
{
    if (!ready || command == NULL ||
        (command->addressBytes != 0U && command->addressBytes != 3U && command->addressBytes != 4U) ||
        command->dummyCycles > 31U) {
        return XSPI_INVALID;
    }
    Xspi_ResultType result = Xspi_Wait(0U, XSPI_BUSY, false);
    if (result != XSPI_OK) {
        return result;
    }
    uint32 ccr = command->octalDtrInstruction ? XSPI_I_OCTAL_DTR_16 : XSPI_I_SINGLE;
    if (command->addressBytes != 0U) {
        ccr |= XSPI_A_SINGLE | (command->addressBytes == 4U ? XSPI_A_32 : XSPI_A_24);
    }
    if (size != 0U) {
        ccr |= XSPI_D_SINGLE;
        XSPI2_DLR = size - 1U;
    }
    XSPI2_FCR = XSPI_CLEAR_FLAGS;
    XSPI2_CR = XSPI_ENABLE | (rx != NULL ? XSPI_INDIRECT_READ : 0U);
    XSPI2_TCR = command->dummyCycles;
    XSPI2_CCR = ccr;
    XSPI2_IR = command->opcode;
    if (command->addressBytes != 0U) {
        XSPI2_AR = command->address;
    }

    for (uint32 i = 0U; i < size && result == XSPI_OK; ++i) {
        result = Xspi_Wait(rx != NULL ? XSPI_FIFO_LEVEL : XSPI_FIFO_READY, 0U, true);
        if (result == XSPI_OK) {
            if (rx != NULL) {
                rx[i] = XSPI2_DR;
            } else {
                XSPI2_DR = tx[i];
            }
        }
    }
    if (result == XSPI_OK) {
        result = Xspi_Wait(XSPI_COMPLETE, XSPI_BUSY, true);
    }
    if (result != XSPI_OK) {
        XSPI2_CR |= XSPI_ABORT;
        if (Xspi_Wait(0U, XSPI_BUSY, false) != XSPI_OK) {
            ready = false;
        }
    }
    XSPI2_FCR = XSPI_CLEAR_FLAGS;
    return result;
}

Xspi_ResultType Xspi_DrvEnableMappedRead(uint8 opcode)
{
    if (!ready || mapped) {
        return XSPI_INVALID;
    }
    const Xspi_ResultType result = Xspi_Wait(0U, XSPI_BUSY, false);
    if (result != XSPI_OK) {
        return result;
    }
    /* 映射配置必须先脱离间接读，避免写 IR 时发起残留命令。 */
    XSPI2_CR = XSPI_ENABLE;
    XSPI2_FCR = XSPI_CLEAR_FLAGS;
    XSPI2_WCCR = 0U;
    XSPI2_TCR = 0U;
    XSPI2_CCR = XSPI_I_SINGLE | XSPI_A_SINGLE | XSPI_A_32 | XSPI_D_SINGLE;
    XSPI2_IR = opcode;
    XSPI2_CR = XSPI_ENABLE | XSPI_MEMORY_MAPPED;
    mapped = true;
    ready = false;
    return XSPI_OK;
}
