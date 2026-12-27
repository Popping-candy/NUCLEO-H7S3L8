#include "Cdd_Nor_Drv.h"

Cdd_Nor_ResultType Cdd_Nor_Init(void)
{
    return Cdd_Nor_DrvInit();
}

Cdd_Nor_ResultType Cdd_Nor_ReadId(uint8 id[3])
{
    return Cdd_Nor_DrvReadId(id);
}

Cdd_Nor_ResultType Cdd_Nor_ReadSfdp(uint32 offset, uint8 *data, uint32 length)
{
    return Cdd_Nor_DrvReadSfdp(offset, data, length);
}

Cdd_Nor_ResultType Cdd_Nor_Read(uint32 offset, uint8 *data, uint32 length)
{
    return Cdd_Nor_DrvRead(offset, data, length);
}

Cdd_Nor_ResultType Cdd_Nor_Write(uint32 offset, const uint8 *data, uint32 length)
{
    return Cdd_Nor_DrvWrite(offset, data, length);
}

Cdd_Nor_ResultType Cdd_Nor_Erase(uint32 offset, uint32 length)
{
    return Cdd_Nor_DrvErase(offset, length);
}

Cdd_Nor_ResultType Cdd_Nor_EnableMappedRead(void)
{
    return Cdd_Nor_DrvEnableMappedRead();
}
