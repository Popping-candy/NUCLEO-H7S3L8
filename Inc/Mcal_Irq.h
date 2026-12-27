#ifndef MCAL_IRQ_H
#define MCAL_IRQ_H
#include "Std_Types.h"

static inline void Mcal_SetIrq(uint8 irq, bool enable)
{
    uint32 offset = (irq / 32U) * 4U;
    uint32 bit = 1UL << (irq % 32U);
    *(volatile uint32 *)(uintptr_t)(0xE000E180U + offset) = bit;
    *(volatile uint32 *)(uintptr_t)(0xE000E280U + offset) = bit;
    if (enable) {
        *(volatile uint8 *)(uintptr_t)(0xE000E400U + irq) = 0x80U;
        *(volatile uint32 *)(uintptr_t)(0xE000E100U + offset) = bit;
    }
    __asm volatile ("dsb\n\tisb" ::: "memory");
}
#endif
