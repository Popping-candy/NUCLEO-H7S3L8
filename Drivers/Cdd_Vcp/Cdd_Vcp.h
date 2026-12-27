#ifndef CDD_VCP_H
#define CDD_VCP_H
#include "Std_Types.h"
#include "Uart.h"

#define CDD_VCP_CAPACITY 256U
typedef struct {
    uint32 received, transmitted, overruns, lineErrors;
    uint16 rxPending, txPending;
} Cdd_Vcp_Stats;

Uart_ResultType Cdd_Vcp_Init(uint32 baud);
void Cdd_Vcp_MainFunction(void);
Std_ReturnType Cdd_Vcp_Write(const uint8 *bytes, uint16 count);
Std_ReturnType Cdd_Vcp_Read(uint8 *byte);
Cdd_Vcp_Stats Cdd_Vcp_GetStats(void);
#endif
