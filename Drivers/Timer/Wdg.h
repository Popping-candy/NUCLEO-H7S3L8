#ifndef WDG_H
#define WDG_H
#include "Std_Types.h"

#define WDG_MODULE_ID 102U
typedef enum { WDGIF_OFF_MODE, WDGIF_SLOW_MODE, WDGIF_FAST_MODE } WdgIf_ModeType;
typedef struct {
    WdgIf_ModeType initialMode;
    uint16 initialTimeoutMs;
    uint16 fastMs;
    uint16 slowMs;
} Wdg_ConfigType;

void Wdg_Init(const Wdg_ConfigType *config);
Std_ReturnType Wdg_SetMode(WdgIf_ModeType mode);
void Wdg_SetTriggerCondition(uint16 timeoutMs);
void Wdg_GetVersionInfo(Std_VersionInfoType *info);
#endif
