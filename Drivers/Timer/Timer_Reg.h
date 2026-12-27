#ifndef TIMER_REG_H
#define TIMER_REG_H
#include "Std_Types.h"
#include "Mcu.h"
#include "Mcu_Reg.h"

typedef struct {
    volatile uint32 cr1, cr2, smcr, dier, sr, egr, ccmr1, ccmr2, ccer;
    volatile uint32 cnt, psc, arr, reserved, ccr1, ccr2;
} Timer_Regs;
_Static_assert(offsetof(Timer_Regs, ccr2) == 0x38U, "TIM_CCR2");
#define TIMER2 ((Timer_Regs *)0x40000000U)
#define TIMER3 ((Timer_Regs *)0x40000400U)
#define TIMER4 ((Timer_Regs *)0x40000800U)
#define TIMER5 ((Timer_Regs *)0x40000C00U)
#define TIMER_CEN 1U
#define TIMER_OPM 8U
#define TIMER_UPDATE 1U
#define TIMER_HZ 1000000U

static inline bool Timer_ClockValid(uint32 hz)
{
    return hz >= TIMER_HZ && (hz % TIMER_HZ) == 0U;
}

/* UG transfers the prescaler and reload. Wait for its flag before unmasking. */
static inline bool Timer_Load(Timer_Regs *timer)
{
    timer->sr = 0U;
    timer->egr = TIMER_UPDATE;
    for (uint32 i = 0U; i < 1024U; ++i) {
        if ((timer->sr & TIMER_UPDATE) != 0U) {
            timer->sr = 0U;
            return true;
        }
    }
    return false;
}
#endif
