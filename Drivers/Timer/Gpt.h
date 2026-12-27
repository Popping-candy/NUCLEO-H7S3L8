#ifndef GPT_H
#define GPT_H
#include "Std_Types.h"

#define GPT_MODULE_ID 100U
#define GptConf_GptChannel_Tick 0U
#define GptConf_GptChannel_Alarm 1U
#define GPT_CHANNEL_COUNT 2U
#define GPT_MIN_TICKS 100U
typedef uint8 Gpt_ChannelType;
typedef uint32 Gpt_ValueType;
typedef void (*Gpt_NotificationType)(void);
typedef enum { GPT_CH_MODE_CONTINUOUS, GPT_CH_MODE_ONESHOT } Gpt_ChannelMode;
typedef struct {
    Gpt_ChannelMode mode;
    Gpt_NotificationType notification;
} Gpt_ChannelConfig;
typedef struct { Gpt_ChannelConfig channel[GPT_CHANNEL_COUNT]; } Gpt_ConfigType;

void Gpt_Init(const Gpt_ConfigType *config);
void Gpt_DeInit(void);
void Gpt_StartTimer(Gpt_ChannelType channel, Gpt_ValueType ticks);
void Gpt_StopTimer(Gpt_ChannelType channel);
Gpt_ValueType Gpt_GetTimeElapsed(Gpt_ChannelType channel);
Gpt_ValueType Gpt_GetTimeRemaining(Gpt_ChannelType channel);
void Gpt_EnableNotification(Gpt_ChannelType channel);
void Gpt_DisableNotification(Gpt_ChannelType channel);
void Gpt_GetVersionInfo(Std_VersionInfoType *info);
#endif
