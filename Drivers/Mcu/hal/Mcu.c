#include "Mcu_Drv.h"
#include "Det.h"
#include "Mcal_Xip.h"

static uint32 enabledClocks;
static uint8 ramDefault[MCU_RAM_SECTIONS];

#define MCU_START_SEC_VAR_CLEARED_32
#include "MemMap.h"
volatile uint32 Mcu_Ram[MCU_RAM_SECTIONS][MCU_RAM_WORDS] MCAL_SECTION;
#define MCU_STOP_SEC_VAR_CLEARED_32
#include "MemMap.h"

Std_ReturnType Mcu_InitRamSection(Mcu_RamSectionType section)
{
    if (enabledClocks == 0U || section >= MCU_RAM_SECTIONS) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 1U, enabledClocks == 0U ? 0x0FU : 0x0DU);
        return E_NOT_OK;
    }
    uint32 fill = 0x01010101U * ramDefault[section];
    for (uint32 i = 0U; i < MCU_RAM_WORDS; ++i) { Mcu_Ram[section][i] = fill; }
    __asm volatile ("dsb" ::: "memory");
    for (uint32 i = 0U; i < MCU_RAM_WORDS; ++i) {
        if (Mcu_Ram[section][i] != fill) {
            (void)Det_ReportRuntimeError(MCU_MODULE_ID, 0U, 1U, 0x81U);
            return E_NOT_OK;
        }
    }
    return E_OK;
}

void Mcu_Init(const Mcu_ConfigType *config)
{
    if (config == NULL || config->clockMask == 0U || (config->clockMask & ~7U) != 0U) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 0U, 0x0AU);
        return;
    }
    for (uint32 i = 0U; i < MCU_RAM_SECTIONS; ++i) { ramDefault[i] = config->ramDefault[i]; }
    enabledClocks = config->clockMask;
    Mcu_DrvInit();
}

Std_ReturnType Mcu_InitClock(Mcu_ClockType profile)
{
    if (Mcal_XipActive() || enabledClocks == 0U || (uint32)profile > MCU_CLOCK_PLL1_600MHZ ||
        (enabledClocks & (1U << (uint32)profile)) == 0U) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 2U, enabledClocks == 0U ? 0x0FU : 0x0BU);
        return E_NOT_OK;
    }
    return Mcu_DrvInitClock(profile) == MCU_CLOCK_OK ? E_OK : E_NOT_OK;
}

Mcu_PllStatusType Mcu_GetPllStatus(void)
{
    if (enabledClocks == 0U) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 4U, 0x0FU);
        return MCU_PLL_STATUS_UNDEFINED;
    }
    return Mcu_DrvPllStatus();
}

Std_ReturnType Mcu_DistributePllClock(void)
{
    if (Mcal_XipActive() || enabledClocks == 0U || Mcu_DrvPllStatus() != MCU_PLL_LOCKED) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 3U, enabledClocks == 0U ? 0x0FU : 0x0EU);
        return E_NOT_OK;
    }
    Mcu_ClockResultType status = Mcu_DrvDistributePllClock();
    if (status != MCU_CLOCK_OK) {
        (void)Det_ReportRuntimeError(MCU_MODULE_ID, 0U, 3U, (uint8)status);
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType Mcu_ApplyClock(Mcu_ClockType profile, uint32 pollLimit)
{
    if (Mcu_InitClock(profile) != E_OK) {
        return E_NOT_OK;
    }
    if (profile == MCU_CLOCK_HSI) {
        return E_OK;
    }
    for (uint32 i = 0U; i < pollLimit; ++i) {
        if (Mcu_GetPllStatus() == MCU_PLL_LOCKED) {
            return Mcu_DistributePllClock();
        }
    }
    Mcu_DrvPllTimeout();
    (void)Det_ReportRuntimeError(MCU_MODULE_ID, 0U, 0x80U, MCU_CLOCK_PLL_LOCK_TIMEOUT);
    return E_NOT_OK;
}

void Mcu_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 9U, 0x10U);
        return;
    }
    *info = (Std_VersionInfoType){0U, MCU_MODULE_ID, 1U, 0U, 0U};
}

uint32 Mcu_GetTimerClockHz(void)
{
    Mcu_ClockInfoType clocks = Mcu_GetClockInfo();
    /* Only the project's APB1 dividers 1 and 2 are qualified. */
    return enabledClocks != 0U && (clocks.apb1Hz == clocks.ahbHz ||
           clocks.apb1Hz * 2U == clocks.ahbHz) ? clocks.ahbHz : 0U;
}

Mcu_ClockInfoType Mcu_GetClockInfo(void)
{
    return Mcu_DrvReadClocks();
}

Mcu_ResetType Mcu_GetResetReason(void)
{
    if (enabledClocks == 0U) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 5U, 0x0FU);
        return MCU_RESET_UNDEFINED;
    }
    uint32 raw = Mcu_DrvResetRawValue();
    if ((raw & ((1U << 28U) | (1U << 26U))) != 0U) { return MCU_WATCHDOG_RESET; }
    if ((raw & (1U << 24U)) != 0U) { return MCU_SW_RESET; }
    if ((raw & (1U << 23U)) != 0U) { return MCU_POWER_ON_RESET; }
    if ((raw & (1U << 21U)) != 0U) { return MCU_BROWN_OUT_RESET; }
    if ((raw & (1U << 22U)) != 0U) { return MCU_EXTERNAL_RESET; }
    return MCU_RESET_UNDEFINED;
}

void Mcu_SetMode(Mcu_ModeType mode)
{
    if (enabledClocks == 0U || (uint32)mode > MCU_MODE_SLEEP) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 8U, enabledClocks == 0U ? 0x0FU : 0x0CU);
        return;
    }
    uint32 primask, basepri, faultmask, ipsr;
    __asm volatile ("mrs %0, primask\n\tmrs %1, basepri\n\t"
                    "mrs %2, faultmask\n\tmrs %3, ipsr"
                    : "=r"(primask), "=r"(basepri), "=r"(faultmask), "=r"(ipsr) : : "memory");
    if (primask != 1U || (basepri | faultmask | ipsr) != 0U) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 8U, 0x80U);
        return;
    }
    volatile uint32 *scr = (volatile uint32 *)0xE000ED10U;
    uint32 original = *scr;
    *scr = original & ~6U; /* No deep sleep or sleep-on-exit. */
    __asm volatile ("dsb\n\tisb" ::: "memory");
    if (mode == MCU_MODE_SLEEP) {
        __asm volatile ("wfi\n\tisb" ::: "memory");
        *scr = original;
        __asm volatile ("dsb\n\tisb" ::: "memory");
    }
}

void Mcu_PerformReset(void)
{
    if (enabledClocks == 0U) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 7U, 0x0FU);
        return;
    }
    volatile uint32 *aircr = (volatile uint32 *)0xE000ED0CU;
    __asm volatile ("dsb" ::: "memory");
    *aircr = 0x05FA0004U | (*aircr & 0x700U);
    __asm volatile ("dsb" ::: "memory");
    for (;;) {}
}

Mcu_RawResetType Mcu_GetResetRawValue(void)
{
    if (enabledClocks == 0U) {
        (void)Det_ReportError(MCU_MODULE_ID, 0U, 6U, 0x0FU);
        return MCU_RAW_RESET_UNDEFINED;
    }
    return Mcu_DrvResetRawValue();
}

Mcu_ClockResultType Mcu_GetLastClockError(void)
{
    return Mcu_DrvLastClockError();
}

Mcu_ClockResultType Mcu_GetFallbackResult(void)
{
    return Mcu_DrvFallbackResult();
}

bool Mcu_EnableUsart3Clock(void)
{
    return Mcu_DrvEnableUsart3Clock();
}

uint32 Mcu_GetUsart3ClockHz(void)
{
    return Mcu_DrvGetUsart3ClockHz();
}

bool Mcu_EnableXspi2Clock(void)
{
    return !Mcal_XipActive() && Mcu_DrvEnableXspi2Clock();
}

uint32 Mcu_GetXspi2ClockHz(void)
{
    return Mcu_DrvGetXspi2ClockHz();
}
