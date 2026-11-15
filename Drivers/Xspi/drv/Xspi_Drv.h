#ifndef XSPI_DRV_H
#define XSPI_DRV_H

#include "Xspi.h"

Xspi_ResultType Xspi_DrvInit(uint32 limitHz);
Xspi_ResultType Xspi_DrvTransfer(const Xspi_CommandType *command, uint8 *rx,
                                const uint8 *tx, uint32 size);

Xspi_ResultType Xspi_DrvEnableMappedRead(uint8 opcode);

#endif
