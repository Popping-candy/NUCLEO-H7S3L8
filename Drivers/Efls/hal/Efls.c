#include "Efls_Drv.h"

Efls_ResultType Efls_Read(uint32 offset, void *destination, uint32 length)
{
    if (!Efls_DrvAcquire()) { return EFLS_BUSY; }
    Efls_ResultType rc = Efls_DrvRead(offset, destination, length);
    Efls_DrvRelease();
    return rc;
}

Efls_ResultType Efls_BlankCheck(uint32 offset, uint32 length)
{
    if (!Efls_DrvAcquire()) { return EFLS_BUSY; }
    Efls_ResultType rc = Efls_DrvBlankCheck(offset, length);
    Efls_DrvRelease();
    return rc;
}

Efls_ResultType Efls_Compare(uint32 offset, const void *expected, uint32 length)
{
    if (!Efls_DrvAcquire()) { return EFLS_BUSY; }
    Efls_ResultType rc = Efls_DrvCompare(offset, expected, length);
    Efls_DrvRelease();
    return rc;
}

Efls_ResultType Efls_Erase(uint32 offset, uint32 length)
{
    if (!Efls_DrvAcquire()) { return EFLS_BUSY; }
    Efls_ResultType rc = Efls_DrvErase(offset, length);
    Efls_DrvRelease();
    return rc;
}

Efls_ResultType Efls_Write(uint32 offset, const void *source, uint32 length)
{
    if (!Efls_DrvAcquire()) { return EFLS_BUSY; }
    Efls_ResultType rc = Efls_DrvWrite(offset, source, length);
    Efls_DrvRelease();
    return rc;
}

uint32 Efls_GetLastFlashFlags(void)
{
    return Efls_DrvLastFlags();
}
