#ifndef MCAL_XIP_H
#define MCAL_XIP_H
#include "Std_Types.h"
#include "MemoryLayout.h"

/* Startup sets VTOR before C initialization. The XIP application has a fresh
 * BSS, so the bootloader's XSPI driver flags cannot protect its instruction bus. */
static inline bool Mcal_XipActive(void)
{
#if defined(MCAL_XIP_IMAGE)
    /* Remain protected after vector relocation to RAM. */
    return true;
#else
    uint32 vtor = *(volatile const uint32 *)0xE000ED08U;
    return (uint32)(vtor - BOARD_NOR_BASE) < BOARD_NOR_SIZE;
#endif
}
#endif
