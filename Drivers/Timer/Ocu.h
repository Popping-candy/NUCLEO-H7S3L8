#ifndef OCU_H
#define OCU_H

#include "Std_Types.h"

#define OCU_MODULE_ID 125U
#define OcuConf_OcuChannel_CompareA 0U
#define OcuConf_OcuChannel_CompareB 1U
#define OCU_CHANNEL_COUNT 2U
#define OCU_COUNTER_HZ 1000000U

typedef uint8 Ocu_ChannelType;
typedef uint16 Ocu_ValueType;
typedef enum { OCU_CM_IN_REF_INTERVAL, OCU_CM_OUT_REF_INTERVAL } Ocu_ReturnType;
typedef enum { OCU_HIGH, OCU_LOW } Ocu_PinStateType;
typedef enum { OCU_SET_HIGH, OCU_SET_LOW, OCU_TOGGLE, OCU_DISABLE } Ocu_PinActionType;

typedef struct {
    Ocu_ValueType threshold;
    void (*notification)(void);
} Ocu_ChannelConfigType;
typedef struct { Ocu_ChannelConfigType channels[OCU_CHANNEL_COUNT]; } Ocu_ConfigType;

/* Both channels use the same 16-bit TIM15 counter. No output pins are assigned. */
void Ocu_Init(const Ocu_ConfigType *config);
void Ocu_DeInit(void);
Std_ReturnType Ocu_StartChannel(Ocu_ChannelType channel);
void Ocu_StopChannel(Ocu_ChannelType channel);
Ocu_ValueType Ocu_GetCounter(Ocu_ChannelType channel);
Ocu_ReturnType Ocu_SetAbsoluteThreshold(Ocu_ChannelType channel, Ocu_ValueType reference, Ocu_ValueType target);
Ocu_ReturnType Ocu_SetRelativeThreshold(Ocu_ChannelType channel, Ocu_ValueType delta);
void Ocu_EnableNotification(Ocu_ChannelType channel);
void Ocu_DisableNotification(Ocu_ChannelType channel);
void Ocu_SetPinState(Ocu_ChannelType channel, Ocu_PinStateType state);
void Ocu_SetPinAction(Ocu_ChannelType channel, Ocu_PinActionType action);
void Ocu_GetVersionInfo(Std_VersionInfoType *info);

#endif
