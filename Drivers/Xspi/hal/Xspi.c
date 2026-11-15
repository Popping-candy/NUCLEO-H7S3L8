#include <stddef.h>
#include "Xspi_Drv.h"

Xspi_ResultType Xspi_Init(uint32 limitHz) { return Xspi_DrvInit(limitHz); }

Xspi_ResultType Xspi_Command(const Xspi_CommandType *command)
{
    return Xspi_DrvTransfer(command, NULL, NULL, 0U);
}

Xspi_ResultType Xspi_Read(const Xspi_CommandType *command, uint8 *data, uint32 size)
{
    return data == NULL || size == 0U ? XSPI_INVALID : Xspi_DrvTransfer(command, data, NULL, size);
}

Xspi_ResultType Xspi_Write(const Xspi_CommandType *command, const uint8 *data, uint32 size)
{
    return data == NULL || size == 0U ? XSPI_INVALID : Xspi_DrvTransfer(command, NULL, data, size);
}

Xspi_ResultType Xspi_EnableMappedRead(uint8 opcode)
{
    return Xspi_DrvEnableMappedRead(opcode);
}
