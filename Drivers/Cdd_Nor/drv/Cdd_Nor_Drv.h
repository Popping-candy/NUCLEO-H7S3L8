#ifndef CDD_NOR_DRV_H
#define CDD_NOR_DRV_H

#include "Cdd_Nor.h"

Cdd_Nor_ResultType Cdd_Nor_DrvInit(void);
Cdd_Nor_ResultType Cdd_Nor_DrvReadId(uint8 id[3]);
Cdd_Nor_ResultType Cdd_Nor_DrvReadSfdp(uint32 offset, uint8 *data, uint32 length);
Cdd_Nor_ResultType Cdd_Nor_DrvRead(uint32 offset, uint8 *data, uint32 length);
Cdd_Nor_ResultType Cdd_Nor_DrvWrite(uint32 offset, const uint8 *data, uint32 length);
Cdd_Nor_ResultType Cdd_Nor_DrvErase(uint32 offset, uint32 length);

Cdd_Nor_ResultType Cdd_Nor_DrvEnableMappedRead(void);

#endif
