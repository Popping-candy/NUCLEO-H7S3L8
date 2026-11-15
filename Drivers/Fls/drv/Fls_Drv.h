#ifndef FLS_DRV_H
#define FLS_DRV_H

#include "Fls.h"

Fls_ResultType Fls_DrvInit(void);
Fls_ResultType Fls_DrvReadId(uint8 id[3]);
Fls_ResultType Fls_DrvReadSfdp(uint32 offset, uint8 *data, uint32 length);
Fls_ResultType Fls_DrvRead(uint32 offset, uint8 *data, uint32 length);
Fls_ResultType Fls_DrvWrite(uint32 offset, const uint8 *data, uint32 length);
Fls_ResultType Fls_DrvErase(uint32 offset, uint32 length);

Fls_ResultType Fls_DrvEnableMappedRead(void);

#endif
