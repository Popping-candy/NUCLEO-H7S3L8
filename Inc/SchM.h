#ifndef SCHM_H
#define SCHM_H

#include "Std_Types.h"

/* Single-core, privileged execution. Restore the caller's interrupt state. */
static inline uint32 SchM_Enter(void)
{
    uint32 key;
    __asm volatile ("mrs %0, primask\n\tcpsid i" : "=r"(key) : : "memory");
    return key;
}

static inline void SchM_Exit(uint32 key)
{
    __asm volatile ("msr primask, %0" : : "r"(key) : "memory");
}
#endif
