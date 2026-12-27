#ifndef CDD_FAULT_H
#define CDD_FAULT_H
#include "Std_Types.h"

typedef struct {
    uint32 version, exception, exceptionReturn, vectorBase;
    uint32 stackPointer, frameValid, pc, lr, xpsr;
    uint32 cfsr, hfsr, mmfar, bfar;
} Cdd_FaultContext;

/* Best effort across warm resets. The caller decides when to acknowledge. */
Std_ReturnType Cdd_Fault_Read(Cdd_FaultContext *context);
void Cdd_Fault_Clear(void);
#endif
