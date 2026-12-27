#ifndef CDD_RTC_H
#define CDD_RTC_H
#include "Std_Types.h"

typedef struct {
    uint32 seconds; /* POSIX epoch, calendar interpreted as UTC */
    uint16 milliseconds;
} Cdd_RtcTime;
typedef enum { CDD_RTC_OK, CDD_RTC_DISABLED, CDD_RTC_NOT_READY, CDD_RTC_INVALID } Cdd_RtcResult;

/* Read-only adoption of a provisioned LSE calendar in 24 h BCD shadow mode. */
Cdd_RtcResult Cdd_Rtc_GetTime(Cdd_RtcTime *time);
Cdd_RtcResult Cdd_Rtc_Decode(uint32 tr, uint32 dr, uint32 ssr, uint32 predivS, Cdd_RtcTime *time);
#endif
