#ifndef ICU_H
#define ICU_H
#include "Std_Types.h"
#define ICU_MODULE_ID 122U
#define IcuConf_IcuChannel_B2 0U
#define IcuConf_IcuChannel_Hsi 1U
#define IcuConf_IcuChannel_Timestamp 2U
#define IcuConf_IcuChannel_Counter 3U
#define IcuConf_IcuChannel_Duty 4U
typedef uint16 Icu_IndexType;
typedef uint16 Icu_EdgeNumberType;
#define ICU_CAPTURE_HZ 4000000U
typedef uint16 Icu_ValueType;
typedef struct { Icu_ValueType ActiveTime, PeriodTime; } Icu_DutyCycleType;
typedef uint8 Icu_ChannelType;
typedef enum { ICU_RISING_EDGE, ICU_FALLING_EDGE, ICU_BOTH_EDGES } Icu_ActivationType;
typedef enum { ICU_ACTIVE, ICU_IDLE } Icu_InputStateType;
typedef struct {
    Icu_ActivationType edge;
    void (*notification)(void);
    void (*timestampNotification)(void);
    bool circularTimestamp;
} Icu_ConfigType;

void Icu_Init(const Icu_ConfigType *config);
void Icu_GetVersionInfo(Std_VersionInfoType *info);
void Icu_StartSignalMeasurement(Icu_ChannelType channel);
void Icu_StopSignalMeasurement(Icu_ChannelType channel);
void Icu_GetDutyCycleValues(Icu_ChannelType channel, Icu_DutyCycleType *values);
Icu_ValueType Icu_GetTimeElapsed(Icu_ChannelType channel);
void Icu_StartTimestamp(Icu_ChannelType channel, Icu_ValueType *buffer, uint16 size, uint16 interval);
void Icu_StopTimestamp(Icu_ChannelType channel);
Icu_IndexType Icu_GetTimestampIndex(Icu_ChannelType channel);
void Icu_ResetEdgeCount(Icu_ChannelType channel);
void Icu_EnableEdgeCount(Icu_ChannelType channel);
void Icu_DisableEdgeCount(Icu_ChannelType channel);
Icu_EdgeNumberType Icu_GetEdgeNumbers(Icu_ChannelType channel);
void Icu_DeInit(void);
void Icu_SetActivationCondition(Icu_ChannelType channel, Icu_ActivationType edge);
void Icu_EnableEdgeDetection(Icu_ChannelType channel);
void Icu_DisableEdgeDetection(Icu_ChannelType channel);
void Icu_EnableNotification(Icu_ChannelType channel);
void Icu_DisableNotification(Icu_ChannelType channel);
Icu_InputStateType Icu_GetInputState(Icu_ChannelType channel);
#endif
