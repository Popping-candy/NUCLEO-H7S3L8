#ifndef FAULT_FRAME_H
#define FAULT_FRAME_H

#include "MemoryLayout.h"
#include "Std_Types.h"

/* ARMv7-M, main stack only. Accept exception return to Handler or Thread
 * with MSP. Extended FP frames need room for 18 more words. */
static inline bool Fault_FrameReadable(uint32 sp, uint32 excReturn, uint32 cfsr)
{
    const uint32 stackingErrors = 0x00003838U;
    const uint32 basic = excReturn | (1U << 4U);
    const uint32 bytes = (excReturn & (1U << 4U)) != 0U ? 32U : 104U;
    return (basic == 0xFFFFFFF1U || basic == 0xFFFFFFF9U) &&
           (cfsr & stackingErrors) == 0U && (sp & 3U) == 0U &&
           sp >= BOARD_APP_STACK_START && sp <= BOARD_APP_STACK_TOP - bytes;
}
#endif
