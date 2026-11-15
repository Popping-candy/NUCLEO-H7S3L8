#include "Fls_Drv.h"

Fls_ResultType Fls_Init(void)
{
    return Fls_DrvInit();
}

Fls_ResultType Fls_ReadId(uint8 id[3])
{
    return Fls_DrvReadId(id);
}

Fls_ResultType Fls_ReadSfdp(uint32 offset, uint8 *data, uint32 length)
{
    return Fls_DrvReadSfdp(offset, data, length);
}

Fls_ResultType Fls_Read(uint32 offset, uint8 *data, uint32 length)
{
    return Fls_DrvRead(offset, data, length);
}

Fls_ResultType Fls_Write(uint32 offset, const uint8 *data, uint32 length)
{
    return Fls_DrvWrite(offset, data, length);
}

Fls_ResultType Fls_Erase(uint32 offset, uint32 length)
{
    return Fls_DrvErase(offset, length);
}

Fls_ResultType Fls_EnableMappedRead(void)
{
    return Fls_DrvEnableMappedRead();
}
