#include <stddef.h>
#include "Delay.h"
#include "Fls_Drv.h"
#include "Fls_Reg.h"
#include "Mcu.h"
#include "NucleoXspi.h"
#include "Xspi.h"

#define FLS_MAX_BUS_HZ 16000000U
#define FLS_READY_TIMEOUT_MS 1000U

static bool ready;
static bool mappedRead;

static Fls_ResultType Fls_FromXspi(Xspi_ResultType result)
{
    if (result == XSPI_OK) {
        return FLS_OK;
    }
    return result == XSPI_TIMEOUT ? FLS_TIMEOUT : FLS_IO_ERROR;
}

static Fls_ResultType Fls_Simple(uint16 opcode, bool octalDtr)
{
    const Xspi_CommandType command = {.opcode = opcode, .octalDtrInstruction = octalDtr};
    return Fls_FromXspi(Xspi_Command(&command));
}

static Fls_ResultType Fls_ReadCommand(uint8 opcode, uint8 addressBytes, uint32 offset,
                                     uint8 dummy, uint8 *data, uint32 length)
{
    const Xspi_CommandType command = {
        .opcode = opcode, .addressBytes = addressBytes, .address = offset, .dummyCycles = dummy
    };
    return Fls_FromXspi(Xspi_Read(&command, data, length));
}

static Fls_ResultType Fls_WaitReady(void)
{
    uint32 start, now;
    const uint32 timeout = (SystemCoreClock / 1000U) * FLS_READY_TIMEOUT_MS;
    if (timeout == 0U || !Delay_GetCycleCount(&start)) {
        return FLS_TIMEOUT;
    }
    do {
        uint8 status;
        const Fls_ResultType result = Fls_ReadCommand(FLS_CMD_RDSR, 0U, 0U, 0U, &status, 1U);
        if (result != FLS_OK || (status & FLS_SR_WIP) == 0U) {
            return result;
        }
    } while (Delay_GetCycleCount(&now) && (uint32)(now - start) < timeout);
    return FLS_TIMEOUT;
}

static Fls_ResultType Fls_CheckId(void)
{
    uint8 id[3];
    const Fls_ResultType result = Fls_ReadCommand(FLS_CMD_ID, 0U, 0U, 0U, id, sizeof id);
    if (result != FLS_OK) {
        return result;
    }
    return id[0] == 0xC2U && id[1] == 0x81U && id[2] == 0x39U ? FLS_OK : FLS_WRONG_DEVICE;
}

Fls_ResultType Fls_DrvInit(void)
{
    if (mappedRead) {
        return FLS_NOT_READY;
    }
    ready = false;
    if (!Nucleo_ConfigureXspi2Pins(false)) {
        return FLS_IO_ERROR;
    }
    Fls_ResultType result = Fls_FromXspi(Xspi_Init(FLS_MAX_BUS_HZ));
    if (result != FLS_OK) {
        return result;
    }
    result = Fls_CheckId();
    if (result == FLS_WRONG_DEVICE) {
        /* MCU 复位不会切断 NOR 电源，先给可能遗留的擦写留出完成时间。 */
        if (!Delay_Ms(FLS_READY_TIMEOUT_MS) || !Nucleo_ConfigureXspi2Pins(true)) {
            return FLS_IO_ERROR;
        }
        result = Fls_Simple(FLS_CMD_OPI_RESET_EN, true);
        if (result == FLS_OK) {
            result = Fls_Simple(FLS_CMD_OPI_RESET, true);
        }
        if (result != FLS_OK || !Delay_Us(100U)) {
            return result == FLS_OK ? FLS_TIMEOUT : result;
        }
        result = Fls_CheckId();
    }
    if (result == FLS_OK) {
        result = Fls_WaitReady();
    }
    ready = result == FLS_OK;
    return result;
}

static bool Fls_InRange(uint32 offset, uint32 length, uint32 capacity)
{
    return offset < capacity && length != 0U && length <= capacity - offset;
}

Fls_ResultType Fls_DrvReadId(uint8 id[3])
{
    if (id == NULL) {
        return FLS_INVALID;
    }
    return ready ? Fls_ReadCommand(FLS_CMD_ID, 0U, 0U, 0U, id, 3U) : FLS_NOT_READY;
}

Fls_ResultType Fls_DrvReadSfdp(uint32 offset, uint8 *data, uint32 length)
{
    if (data == NULL || !Fls_InRange(offset, length, 0x1000000U)) {
        return FLS_INVALID;
    }
    return ready ? Fls_ReadCommand(FLS_CMD_SFDP, 3U, offset, 8U, data, length) : FLS_NOT_READY;
}

Fls_ResultType Fls_DrvRead(uint32 offset, uint8 *data, uint32 length)
{
    if (data == NULL || !Fls_InRange(offset, length, FLS_SIZE)) {
        return FLS_INVALID;
    }
    if (!ready) {
        return FLS_NOT_READY;
    }
    const Fls_ResultType result = Fls_WaitReady();
    return result == FLS_OK ? Fls_ReadCommand(FLS_CMD_READ4, 4U, offset, 0U, data, length) : result;
}

static Fls_ResultType Fls_WriteEnable(void)
{
    Fls_ResultType result = Fls_WaitReady();
    if (result == FLS_OK) {
        result = Fls_Simple(FLS_CMD_WREN, false);
    }
    if (result != FLS_OK) {
        return result;
    }
    uint8 status;
    result = Fls_ReadCommand(FLS_CMD_RDSR, 0U, 0U, 0U, &status, 1U);
    if (result != FLS_OK) {
        return result;
    }
    return (status & FLS_SR_WEL) != 0U ? FLS_OK : FLS_WRITE_DISABLED;
}

static Fls_ResultType Fls_CheckWrite(void)
{
    Fls_ResultType result = Fls_WaitReady();
    if (result != FLS_OK) {
        return result;
    }
    uint8 security;
    result = Fls_ReadCommand(FLS_CMD_RDSCUR, 0U, 0U, 0U, &security, 1U);
    if (result != FLS_OK) {
        return result;
    }
    return (security & FLS_SECURITY_FAILURE) == 0U ? FLS_OK : FLS_DEVICE_ERROR;
}

Fls_ResultType Fls_DrvWrite(uint32 offset, const uint8 *data, uint32 length)
{
    if (data == NULL || !Fls_InRange(offset, length, FLS_SIZE)) {
        return FLS_INVALID;
    }
    if (!ready) {
        return FLS_NOT_READY;
    }
    while (length != 0U) {
        const uint32 available = FLS_PAGE_SIZE - (offset % FLS_PAGE_SIZE);
        const uint32 count = length < available ? length : available;
        const Xspi_CommandType command = {.opcode = FLS_CMD_PROGRAM4, .addressBytes = 4U, .address = offset};
        Fls_ResultType result = Fls_WriteEnable();
        if (result == FLS_OK) {
            result = Fls_FromXspi(Xspi_Write(&command, data, count));
        }
        if (result == FLS_OK) {
            result = Fls_CheckWrite();
        }
        if (result != FLS_OK) {
            return result;
        }
        data += count;
        length -= count;
        offset += count;
    }
    return FLS_OK;
}

Fls_ResultType Fls_DrvErase(uint32 offset, uint32 length)
{
    if (!Fls_InRange(offset, length, FLS_SIZE) || offset % FLS_SECTOR_SIZE != 0U ||
        length % FLS_SECTOR_SIZE != 0U) {
        return FLS_INVALID;
    }
    if (!ready) {
        return FLS_NOT_READY;
    }
    for (uint32 end = offset + length; offset < end; offset += FLS_SECTOR_SIZE) {
        const Xspi_CommandType command = {.opcode = FLS_CMD_SECTOR4, .addressBytes = 4U, .address = offset};
        Fls_ResultType result = Fls_WriteEnable();
        if (result == FLS_OK) {
            result = Fls_FromXspi(Xspi_Command(&command));
        }
        if (result == FLS_OK) {
            result = Fls_CheckWrite();
        }
        if (result != FLS_OK) {
            return result;
        }
    }
    return FLS_OK;
}

Fls_ResultType Fls_DrvEnableMappedRead(void)
{
    if (!ready) {
        return FLS_NOT_READY;
    }
    Fls_ResultType result = Fls_WaitReady();
    if (result == FLS_OK) {
        result = Fls_FromXspi(Xspi_EnableMappedRead(FLS_CMD_READ4));
    }
    if (result == FLS_OK) {
        mappedRead = true;
        ready = false;
    }
    return result;
}
