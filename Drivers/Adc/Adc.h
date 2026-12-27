#ifndef ADC_H
#define ADC_H
#include "Std_Types.h"

#define ADC_MODULE_ID 123U
#define AdcConf_AdcGroup_Internal 0U
#define ADC_GROUP_SAMPLES 2U

typedef uint8 Adc_GroupType;
typedef uint16 Adc_ValueGroupType;
typedef uint16 Adc_StreamNumSampleType;
typedef enum { ADC_IDLE, ADC_BUSY, ADC_COMPLETED, ADC_STREAM_COMPLETED } Adc_StatusType;
typedef struct {
    void (*notification)(void);
    uint16 triggerPeriodUs; /* 0: software. 200..65535: TIM3 TRGO per rank. */
} Adc_ConfigType;

/* ADC1, 12-bit. Buffer order: VREFINT, temperature sensor. */
void Adc_Init(const Adc_ConfigType *config);
void Adc_DeInit(void);
Std_ReturnType Adc_SetupResultBuffer(Adc_GroupType group, Adc_ValueGroupType *buffer);
void Adc_StartGroupConversion(Adc_GroupType group);
void Adc_StopGroupConversion(Adc_GroupType group);
Adc_StatusType Adc_GetGroupStatus(Adc_GroupType group);
Std_ReturnType Adc_ReadGroup(Adc_GroupType group, Adc_ValueGroupType *values);
/* Consumes one complete round. The next conversion may overwrite the buffer. */
Adc_StreamNumSampleType Adc_GetStreamLastPointer(Adc_GroupType group, Adc_ValueGroupType **last);
void Adc_EnableGroupNotification(Adc_GroupType group);
void Adc_DisableGroupNotification(Adc_GroupType group);
void Adc_EnableHardwareTrigger(Adc_GroupType group);
void Adc_DisableHardwareTrigger(Adc_GroupType group);
void Adc_MainFunction(void);
void Adc_GetVersionInfo(Std_VersionInfoType *info);
#endif
