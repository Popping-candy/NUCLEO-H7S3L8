#include "Wdg.h"
#include "Timer_Reg.h"
#include "Mcal_Irq.h"
#include "Det.h"
#include "SchM.h"

#define IWDG_KR MCU_REG32(0x58004800U)
#define IWDG_PR MCU_REG32(0x58004804U)
#define IWDG_RLR MCU_REG32(0x58004808U)
#define IWDG_SR MCU_REG32(0x5800480CU)
#define IWDG_START 0xCCCCU
#define IWDG_UNLOCK 0x5555U
#define IWDG_RELOAD 0xAAAAU
#define TIM6 ((Timer_Regs *)0x40001000U)
#define TIM6_GATE (1UL << 4U)
#define TIM6_IRQ 55U
static Wdg_ConfigType settings;
static volatile uint16 remainingMs;
static bool initialized;

static bool Wdg_Program(WdgIf_ModeType mode)
{
    /* LSI nominal 32 kHz, PR=3 divides by 32. No OFF mode after START. */
    uint16 ms = mode == WDGIF_FAST_MODE ? settings.fastMs : settings.slowMs;
    IWDG_KR = IWDG_UNLOCK;
    IWDG_PR = 3U;
    IWDG_RLR = ms - 1U;
    if (!Mcu_RegWait(&IWDG_SR, 3U, 0U) || IWDG_PR != 3U || IWDG_RLR != ms - 1U) {
        IWDG_KR = 0U;
        return false;
    }
    IWDG_KR = IWDG_RELOAD;
    IWDG_KR = 0U;
    return true;
}

void Wdg_Init(const Wdg_ConfigType *config)
{
    uint32 hz = Mcu_GetTimerClockHz();
    if (initialized || config == NULL || !Timer_ClockValid(hz) ||
        (config->initialMode != WDGIF_FAST_MODE && config->initialMode != WDGIF_SLOW_MODE) ||
        config->fastMs < 20U || config->fastMs >= config->slowMs || config->slowMs > 4096U ||
        config->initialTimeoutMs == 0U) {
        (void)Det_ReportError(WDG_MODULE_ID, 0U, 0U, initialized ? 0x10U : 0x12U);
        return;
    }
    settings = *config;
    MCU_RCC_APB1ENR1 |= TIM6_GATE;
    (void)MCU_RCC_APB1ENR1;
    TIM6->cr1 = 0U;
    TIM6->dier = 0U;
    TIM6->psc = hz / TIMER_HZ - 1U;
    TIM6->arr = 999U;
    if (!Timer_Load(TIM6)) {
        (void)Det_ReportRuntimeError(WDG_MODULE_ID, 0U, 0U, 0x80U);
        return;
    }
    IWDG_KR = IWDG_START;
    if (!Wdg_Program(config->initialMode)) {
        (void)Det_ReportRuntimeError(WDG_MODULE_ID, 0U, 0U, 0x81U);
        return;
    }
    remainingMs = config->initialTimeoutMs;
    initialized = true;
    Mcal_SetIrq(TIM6_IRQ, true);
    TIM6->dier = TIMER_UPDATE;
    TIM6->cr1 = TIMER_CEN;
}

Std_ReturnType Wdg_SetMode(WdgIf_ModeType mode)
{
    if (!initialized || (mode != WDGIF_FAST_MODE && mode != WDGIF_SLOW_MODE)) {
        (void)Det_ReportError(WDG_MODULE_ID, 0U, 1U, initialized ? 0x11U : 0x10U);
        return E_NOT_OK;
    }
    if (remainingMs == 0U) {
        return E_NOT_OK;
    }
    /* Keep other IRQs live while the asynchronous LSI domain synchronizes. */
    TIM6->dier = 0U;
    bool ok = Wdg_Program(mode);
    if (ok) {
        TIM6->dier = TIMER_UPDATE;
    } else {
        remainingMs = 0U;
        (void)Det_ReportRuntimeError(WDG_MODULE_ID, 0U, 1U, 0x81U);
    }
    return ok ? E_OK : E_NOT_OK;
}

void Wdg_SetTriggerCondition(uint16 timeoutMs)
{
    uint32 key = SchM_Enter();
    if (initialized) {
        remainingMs = timeoutMs;
    } else {
        (void)Det_ReportError(WDG_MODULE_ID, 0U, 3U, 0x10U);
    }
    SchM_Exit(key);
}

void TIM6_IRQHandler(void)
{
    if ((TIM6->sr & TIM6->dier & TIMER_UPDATE) != 0U) {
        TIM6->sr = 0U;
        if (remainingMs > 0U) {
            --remainingMs;
            IWDG_KR = IWDG_RELOAD;
        }
    }
    __asm volatile ("dsb" ::: "memory");
}

void Wdg_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(WDG_MODULE_ID, 0U, 4U, 0x14U);
        return;
    }
    *info = (Std_VersionInfoType){0U, WDG_MODULE_ID, 1U, 0U, 0U};
}
