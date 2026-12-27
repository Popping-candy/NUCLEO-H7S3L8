#include "Mcal_Xip.h"
#include <stddef.h>
#include "Delay.h"
#include "Cdd_Nor_Drv.h"
#include "Cdd_Nor_Reg.h"
#include "Mcu.h"
#include "NucleoXspi.h"
#include "Xspi.h"

#define CDD_NOR_MAX_BUS_HZ 16000000U
#define CDD_NOR_READY_TIMEOUT_MS 1000U

static bool ready;
static bool mappedRead;

static Cdd_Nor_ResultType Cdd_Nor_FromXspi(Xspi_ResultType result)
{
    if (result == XSPI_OK) {
        return CDD_NOR_OK;
    }
    return result == XSPI_TIMEOUT ? CDD_NOR_TIMEOUT : CDD_NOR_IO_ERROR;
}

static Cdd_Nor_ResultType Cdd_Nor_Simple(uint16 opcode, bool octalDtr)
{
    const Xspi_CommandType command = {.opcode = opcode, .octalDtrInstruction = octalDtr};
    return Cdd_Nor_FromXspi(Xspi_Command(&command));
}

static Cdd_Nor_ResultType Cdd_Nor_ReadCommand(uint8 opcode, uint8 addressBytes, uint32 offset,
                                     uint8 dummy, uint8 *data, uint32 length)
{
    const Xspi_CommandType command = {
        .opcode = opcode, .addressBytes = addressBytes, .address = offset, .dummyCycles = dummy
    };
    return Cdd_Nor_FromXspi(Xspi_Read(&command, data, length));
}

static Cdd_Nor_ResultType Cdd_Nor_WaitReady(void)
{
    uint32 start, now;
    const uint32 timeout = (SystemCoreClock / 1000U) * CDD_NOR_READY_TIMEOUT_MS;
    if (timeout == 0U || !Delay_GetCycleCount(&start)) {
        return CDD_NOR_TIMEOUT;
    }
    do {
        uint8 status;
        const Cdd_Nor_ResultType result = Cdd_Nor_ReadCommand(CDD_NOR_CMD_RDSR, 0U, 0U, 0U, &status, 1U);
        if (result != CDD_NOR_OK || (status & CDD_NOR_SR_WIP) == 0U) {
            return result;
        }
    } while (Delay_GetCycleCount(&now) && (uint32)(now - start) < timeout);
    return CDD_NOR_TIMEOUT;
}

static Cdd_Nor_ResultType Cdd_Nor_CheckId(void)
{
    uint8 id[3];
    const Cdd_Nor_ResultType result = Cdd_Nor_ReadCommand(CDD_NOR_CMD_ID, 0U, 0U, 0U, id, sizeof id);
    if (result != CDD_NOR_OK) {
        return result;
    }
    return id[0] == 0xC2U && id[1] == 0x81U && id[2] == 0x39U ? CDD_NOR_OK : CDD_NOR_WRONG_DEVICE;
}

Cdd_Nor_ResultType Cdd_Nor_DrvInit(void)
{
    if (mappedRead || Mcal_XipActive()) {
        return CDD_NOR_NOT_READY;
    }
    ready = false;
    if (!Nucleo_ConfigureXspi2Pins(false)) {
        return CDD_NOR_IO_ERROR;
    }
    Cdd_Nor_ResultType result = Cdd_Nor_FromXspi(Xspi_Init(CDD_NOR_MAX_BUS_HZ));
    if (result != CDD_NOR_OK) {
        return result;
    }
    result = Cdd_Nor_CheckId();
    if (result == CDD_NOR_WRONG_DEVICE) {
        /* MCU 复位不会切断 NOR 电源，先给可能遗留的擦写留出完成时间。 */
        if (!Delay_Ms(CDD_NOR_READY_TIMEOUT_MS) || !Nucleo_ConfigureXspi2Pins(true)) {
            return CDD_NOR_IO_ERROR;
        }
        result = Cdd_Nor_Simple(CDD_NOR_CMD_OPI_RESET_EN, true);
        if (result == CDD_NOR_OK) {
            result = Cdd_Nor_Simple(CDD_NOR_CMD_OPI_RESET, true);
        }
        if (result != CDD_NOR_OK || !Delay_Us(100U)) {
            return result == CDD_NOR_OK ? CDD_NOR_TIMEOUT : result;
        }
        result = Cdd_Nor_CheckId();
    }
    if (result == CDD_NOR_OK) {
        result = Cdd_Nor_WaitReady();
    }
    ready = result == CDD_NOR_OK;
    return result;
}

static bool Cdd_Nor_InRange(uint32 offset, uint32 length, uint32 capacity)
{
    return offset < capacity && length != 0U && length <= capacity - offset;
}

Cdd_Nor_ResultType Cdd_Nor_DrvReadId(uint8 id[3])
{
    if (id == NULL) {
        return CDD_NOR_INVALID;
    }
    return ready ? Cdd_Nor_ReadCommand(CDD_NOR_CMD_ID, 0U, 0U, 0U, id, 3U) : CDD_NOR_NOT_READY;
}

Cdd_Nor_ResultType Cdd_Nor_DrvReadSfdp(uint32 offset, uint8 *data, uint32 length)
{
    if (data == NULL || !Cdd_Nor_InRange(offset, length, 0x1000000U)) {
        return CDD_NOR_INVALID;
    }
    return ready ? Cdd_Nor_ReadCommand(CDD_NOR_CMD_SFDP, 3U, offset, 8U, data, length) : CDD_NOR_NOT_READY;
}

Cdd_Nor_ResultType Cdd_Nor_DrvRead(uint32 offset, uint8 *data, uint32 length)
{
    if (data == NULL || !Cdd_Nor_InRange(offset, length, CDD_NOR_SIZE)) {
        return CDD_NOR_INVALID;
    }
    if (!ready) {
        return CDD_NOR_NOT_READY;
    }
    const Cdd_Nor_ResultType result = Cdd_Nor_WaitReady();
    return result == CDD_NOR_OK ? Cdd_Nor_ReadCommand(CDD_NOR_CMD_READ4, 4U, offset, 0U, data, length) : result;
}

static Cdd_Nor_ResultType Cdd_Nor_WriteEnable(void)
{
    Cdd_Nor_ResultType result = Cdd_Nor_WaitReady();
    if (result == CDD_NOR_OK) {
        result = Cdd_Nor_Simple(CDD_NOR_CMD_WREN, false);
    }
    if (result != CDD_NOR_OK) {
        return result;
    }
    uint8 status;
    result = Cdd_Nor_ReadCommand(CDD_NOR_CMD_RDSR, 0U, 0U, 0U, &status, 1U);
    if (result != CDD_NOR_OK) {
        return result;
    }
    return (status & CDD_NOR_SR_WEL) != 0U ? CDD_NOR_OK : CDD_NOR_WRITE_DISABLED;
}

static Cdd_Nor_ResultType Cdd_Nor_CheckWrite(void)
{
    Cdd_Nor_ResultType result = Cdd_Nor_WaitReady();
    if (result != CDD_NOR_OK) {
        return result;
    }
    uint8 security;
    result = Cdd_Nor_ReadCommand(CDD_NOR_CMD_RDSCUR, 0U, 0U, 0U, &security, 1U);
    if (result != CDD_NOR_OK) {
        return result;
    }
    return (security & CDD_NOR_SECURITY_FAILURE) == 0U ? CDD_NOR_OK : CDD_NOR_DEVICE_ERROR;
}

Cdd_Nor_ResultType Cdd_Nor_DrvWrite(uint32 offset, const uint8 *data, uint32 length)
{
    if (data == NULL || !Cdd_Nor_InRange(offset, length, CDD_NOR_SIZE)) {
        return CDD_NOR_INVALID;
    }
    if (!ready) {
        return CDD_NOR_NOT_READY;
    }
    while (length != 0U) {
        const uint32 available = CDD_NOR_PAGE_SIZE - (offset % CDD_NOR_PAGE_SIZE);
        const uint32 count = length < available ? length : available;
        const Xspi_CommandType command = {.opcode = CDD_NOR_CMD_PROGRAM4, .addressBytes = 4U, .address = offset};
        Cdd_Nor_ResultType result = Cdd_Nor_WriteEnable();
        if (result == CDD_NOR_OK) {
            result = Cdd_Nor_FromXspi(Xspi_Write(&command, data, count));
        }
        if (result == CDD_NOR_OK) {
            result = Cdd_Nor_CheckWrite();
        }
        if (result != CDD_NOR_OK) {
            return result;
        }
        data += count;
        length -= count;
        offset += count;
    }
    return CDD_NOR_OK;
}

Cdd_Nor_ResultType Cdd_Nor_DrvErase(uint32 offset, uint32 length)
{
    if (!Cdd_Nor_InRange(offset, length, CDD_NOR_SIZE) || offset % CDD_NOR_SECTOR_SIZE != 0U ||
        length % CDD_NOR_SECTOR_SIZE != 0U) {
        return CDD_NOR_INVALID;
    }
    if (!ready) {
        return CDD_NOR_NOT_READY;
    }
    for (uint32 end = offset + length; offset < end; offset += CDD_NOR_SECTOR_SIZE) {
        const Xspi_CommandType command = {.opcode = CDD_NOR_CMD_SECTOR4, .addressBytes = 4U, .address = offset};
        Cdd_Nor_ResultType result = Cdd_Nor_WriteEnable();
        if (result == CDD_NOR_OK) {
            result = Cdd_Nor_FromXspi(Xspi_Command(&command));
        }
        if (result == CDD_NOR_OK) {
            result = Cdd_Nor_CheckWrite();
        }
        if (result != CDD_NOR_OK) {
            return result;
        }
    }
    return CDD_NOR_OK;
}

Cdd_Nor_ResultType Cdd_Nor_DrvEnableMappedRead(void)
{
    if (!ready) {
        return CDD_NOR_NOT_READY;
    }
    Cdd_Nor_ResultType result = Cdd_Nor_WaitReady();
    if (result == CDD_NOR_OK) {
        result = Cdd_Nor_FromXspi(Xspi_EnableMappedRead(CDD_NOR_CMD_READ4));
    }
    if (result == CDD_NOR_OK) {
        mappedRead = true;
        ready = false;
    }
    return result;
}
