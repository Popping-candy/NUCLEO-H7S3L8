#include "Cdd_Rtc.h"
#include "SchM.h"
#include "Mcu_Reg.h"

#define RCC_BDCR MCU_REG32(0x58024470U)
#define RCC_APB4ENR MCU_REG32(0x58024554U)
#define RTC_GATE (1U << 16U)
#define RTC_TR MCU_REG32(0x58004000U)
#define RTC_DR MCU_REG32(0x58004004U)
#define RTC_SSR MCU_REG32(0x58004008U)
#define RTC_ICSR MCU_REG32(0x5800400CU)
#define RTC_PRER MCU_REG32(0x58004010U)
#define RTC_CR MCU_REG32(0x58004018U)

static uint32 Bcd(uint32 value)
{
    uint32 lo = value & 15U;
    uint32 hi = value >> 4U;
    return hi <= 9U && lo <= 9U ? hi * 10U + lo : UINT32_MAX;
}

Cdd_RtcResult Cdd_Rtc_Decode(uint32 tr, uint32 dr, uint32 ssr, uint32 predivS, Cdd_RtcTime *time)
{
    static const uint8 daysPerMonth[] = {31U,28U,31U,30U,31U,30U,31U,31U,30U,31U,30U,31U};
    uint32 year = Bcd(dr >> 16U);
    uint32 month = Bcd((dr >> 8U) & 31U);
    uint32 day = Bcd(dr & 255U);
    uint32 hour = Bcd(tr >> 16U);
    uint32 minute = Bcd((tr >> 8U) & 255U);
    uint32 second = Bcd(tr & 255U);
    if (time == NULL || year > 99U || month == 0U || month > 12U ||
        day == 0U || hour > 23U || minute > 59U || second > 59U ||
        ssr > predivS || predivS > 32767U) {
        return CDD_RTC_INVALID;
    }
    /* Within 2000..2099 the leap years are exactly the multiples of four. */
    uint32 days = year * 365U + (year + 3U) / 4U;
    for (uint32 m = 1U; m <= month; ++m) {
        uint32 limit = daysPerMonth[m - 1U];
        if (m == 2U && year % 4U == 0U) { ++limit; }
        if (m < month) { days += limit; }
        else if (day > limit) { return CDD_RTC_INVALID; }
    }
    days += day - 1U;
    if (((dr >> 13U) & 7U) != (days + 5U) % 7U + 1U) {
        return CDD_RTC_INVALID;
    }
    time->seconds = 946684800U + days * 86400U + hour * 3600U + minute * 60U + second;
    time->milliseconds = (uint16)((predivS - ssr) * 1000U / (predivS + 1U));
    return CDD_RTC_OK;
}

Cdd_RtcResult Cdd_Rtc_GetTime(Cdd_RtcTime *time)
{
    if (time == NULL) { return CDD_RTC_INVALID; }
    uint32 key = SchM_Enter();
    if ((RCC_BDCR & 0x8302U) != 0x8102U) {
        SchM_Exit(key);
        return CDD_RTC_DISABLED;
    }
    uint32 previous = RCC_APB4ENR & RTC_GATE;
    RCC_APB4ENR |= RTC_GATE;
    (void)RCC_APB4ENR;
    /* BIN=0, INIT=0, RSF=1, no pending shift. Read DR last to unlock. */
    bool ready = (RTC_ICSR & 0x3A8U) == 0x20U && (RTC_CR & 0x60U) == 0U;
    uint32 prediv = RTC_PRER & 0x7FFFU;
    uint32 ssr = RTC_SSR;
    uint32 tr = RTC_TR;
    uint32 dr = RTC_DR;
    if (previous == 0U) { RCC_APB4ENR &= ~RTC_GATE; }
    SchM_Exit(key);
    return ready ? Cdd_Rtc_Decode(tr, dr, ssr, prediv, time) : CDD_RTC_NOT_READY;
}
