#ifndef PWM_H
#define PWM_H
#include "Std_Types.h"
#define PWM_MODULE_ID 121U
#define PwmConf_PwmChannel_LD2 0U
#define PWM_FULL_DUTY 0x8000U

typedef uint8 Pwm_ChannelType;
typedef uint16 Pwm_PeriodType;
typedef enum { PWM_LOW, PWM_HIGH } Pwm_OutputStateType;
typedef enum { PWM_RISING_EDGE, PWM_FALLING_EDGE, PWM_BOTH_EDGES } Pwm_EdgeNotificationType;
#define PWM_NOTIFY_MIN_PERIOD_US 100U
typedef struct {
    Pwm_PeriodType periodUs;
    uint16 duty;
    void (*notification)(void);
} Pwm_ConfigType;

void Pwm_Init(const Pwm_ConfigType *config);
void Pwm_DeInit(void);
void Pwm_SetDutyCycle(Pwm_ChannelType channel, uint16 duty);
void Pwm_SetPeriodAndDuty(Pwm_ChannelType channel, Pwm_PeriodType period, uint16 duty);
void Pwm_SetOutputToIdle(Pwm_ChannelType channel);
Pwm_OutputStateType Pwm_GetOutputState(Pwm_ChannelType channel);
void Pwm_EnableNotification(Pwm_ChannelType channel, Pwm_EdgeNotificationType edge);
void Pwm_DisableNotification(Pwm_ChannelType channel);
void Pwm_GetVersionInfo(Std_VersionInfoType *info);
#endif
