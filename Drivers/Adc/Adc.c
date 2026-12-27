#include "Adc.h"
#include "Delay.h"
#include "SchM.h"
#include "Det.h"
#include "Mcu_Reg.h"
#include "Mcu.h"
#include "Timer_Reg.h"

#define TIM3_GATE (1U << 1U)
#define ADC_TIM3_TRGO ((4U << 5U) | (1U << 10U) | (1U << 16U))
#define ADC_JQDIS (1UL << 31U)

#define RCC_AHB1ENR MCU_REG32(0x58024538U)
#define ADC_GATE (1U << 5U)
#define ADC_ISR MCU_REG32(0x40022000U)
#define ADC_CR MCU_REG32(0x40022008U)
#define ADC_CFGR MCU_REG32(0x4002200CU)
#define ADC_SMPR2 MCU_REG32(0x40022018U)
#define ADC_SQR1 MCU_REG32(0x40022030U)
#define ADC_DR MCU_REG32(0x40022040U)
#define ADC_CCR MCU_REG32(0x40022308U)
#define ADCAL (1U << 31U)
#define ADVREGEN (1U << 28U)
#define DEEPPWD (1U << 29U)
#define ADSTP (1U << 4U)
#define ADSTART (1U << 2U)
#define ADDIS (1U << 1U)
#define ADEN 1U
#define ADRDY 1U
#define EOC 4U
#define EOS 8U
#define OVR 16U
#define ADC_CCR_INTERNAL ((1U << 22U) | (1U << 23U))
#define ADC_DIV4 (2U << 18U)
#define ADC_CLKP (2U << 24U)

static bool initialized, notify, stopping;
static void (*callback)(void);
static Adc_ValueGroupType *target;
static volatile Adc_StatusType state;
static uint8 sample;
static uint16 staging[ADC_GROUP_SAMPLES];
static uint32 started;
static uint16 periodUs;

static bool Adc_Check(uint8 group, uint8 api)
{
    if (!initialized || group != AdcConf_AdcGroup_Internal) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, api, initialized ? 0x15U : 0x0AU);
        return false;
    }
    return true;
}

static bool Adc_PowerUp(void)
{
    ADC_CR = 0U;
    ADC_CR = ADVREGEN;
    ADC_CCR = ADC_CCR_INTERNAL | ADC_DIV4;
    if (!Delay_Us(50U)) {
        return false;
    }
    ADC_CR |= ADCAL;
    if (!Mcu_RegWait(&ADC_CR, ADCAL, 0U) || !Delay_Us(5U)) {
        return false;
    }
    ADC_CFGR = ADC_JQDIS;
    ADC_SMPR2 = (7U << 21U) | (7U << 18U);
    ADC_ISR = ADRDY | EOC | EOS | OVR;
    ADC_CR |= ADEN;
    return Mcu_RegWait(&ADC_ISR, ADRDY, ADRDY);
}

void Adc_Init(const Adc_ConfigType *config)
{
    /* CLKP is shared with SPI. Accept only the project's default HSI source. */
    if (initialized || config == NULL || (RCC_AHB1ENR & ADC_GATE) != 0U ||
        (MCU_RCC_CCIPR1 & (3U << 28U)) != 0U || (MCU_RCC_CR & MCU_HSIRDY) == 0U) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, 0U, initialized ? 0x0DU : 0x0EU);
        return;
    }
    if (config->triggerPeriodUs != 0U && (config->triggerPeriodUs < 200U ||
        (MCU_RCC_APB1ENR1 & TIM3_GATE) != 0U || !Timer_ClockValid(Mcu_GetTimerClockHz()))) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, 0U, 0x0EU);
        return;
    }
    Mcu_RegUpdate(&MCU_RCC_CCIPR1, 3U << 24U, ADC_CLKP);
    RCC_AHB1ENR |= ADC_GATE;
    (void)RCC_AHB1ENR;
    if (!Adc_PowerUp()) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 0U, 0x80U);
        RCC_AHB1ENR &= ~ADC_GATE;
        return;
    }
    periodUs = config->triggerPeriodUs;
    if (periodUs != 0U) {
        MCU_RCC_APB1ENR1 |= TIM3_GATE;
        (void)MCU_RCC_APB1ENR1;
        MCU_RCC_APB1RSTR1 |= TIM3_GATE;
        (void)MCU_RCC_APB1RSTR1;
        MCU_RCC_APB1RSTR1 &= ~TIM3_GATE;
        TIMER3->psc = Mcu_GetTimerClockHz() / TIMER_HZ - 1U;
        TIMER3->arr = periodUs - 1U;
    }
    initialized = true;
    stopping = false;
    state = ADC_IDLE;
    callback = config->notification;
    target = NULL;
    notify = false;
}

Std_ReturnType Adc_SetupResultBuffer(Adc_GroupType group, Adc_ValueGroupType *buffer)
{
    if (!Adc_Check(group, 0x0CU)) {
        return E_NOT_OK;
    }
    if (buffer == NULL) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, 0x0CU, 0x14U);
        return E_NOT_OK;
    }
    if (state != ADC_IDLE) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 0x0CU, 0x0BU);
        return E_NOT_OK;
    }
    target = buffer;
    return E_OK;
}

static void Adc_StartSample(void)
{
    /* Software sequencing avoids losing the first result between polls. */
    ADC_SQR1 = (sample == 0U ? 17U : 16U) << 6U;
    ADC_ISR = EOC | EOS | OVR;
    (void)Delay_GetCycleCount(&started);
    ADC_CR |= ADSTART;
}

void Adc_StartGroupConversion(Adc_GroupType group)
{
    if (!Adc_Check(group, 2U)) {
        return;
    }
    if (periodUs != 0U) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, 2U, 0x17U);
        return;
    }
    if (target == NULL) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, 2U, 0x19U);
        return;
    }
    if (state == ADC_BUSY) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 2U, 0x0BU);
        return;
    }
    state = ADC_BUSY;
    sample = 0U;
    Adc_StartSample();
}

static bool Adc_Stop(void)
{
    /* Latch cancellation until ADSTART and ADSTP have both cleared. */
    stopping = true;
    if (periodUs != 0U) {
        TIMER3->cr1 = 0U;
        TIMER3->cr2 = 0U;
    }
    if ((ADC_CR & ADSTART) != 0U) {
        ADC_CR |= ADSTP;
    }
    if (!Mcu_RegWait(&ADC_CR, ADSTART | ADSTP, 0U)) { return false; }
    stopping = false;
    ADC_ISR = EOC | EOS | OVR;
    state = ADC_IDLE;
    return true;
}

static void Adc_Cancel(Adc_GroupType group, uint8 api, bool hardware)
{
    if (!Adc_Check(group, api)) { return; }
    if (hardware != (periodUs != 0U)) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, api, 0x17U);
    } else if (state == ADC_IDLE) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, api, 0x0CU);
    } else {
        notify = false;
        if (!Adc_Stop()) {
            (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, api, 0x80U);
        }
    }
}

void Adc_StopGroupConversion(Adc_GroupType group)
{
    Adc_Cancel(group, 3U, false);
}

void Adc_DisableHardwareTrigger(Adc_GroupType group)
{
    Adc_Cancel(group, 6U, true);
}

void Adc_EnableHardwareTrigger(Adc_GroupType group)
{
    if (!Adc_Check(group, 5U)) { return; }
    if (state == ADC_BUSY) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 5U, 0x0BU);
        return;
    }
    if (periodUs == 0U || target == NULL) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, 5U,
                              periodUs == 0U ? 0x17U : 0x19U);
        return;
    }
    /* UG first, then arm the ADC and finally expose the update event as TRGO. */
    if (!Timer_Load(TIMER3) || !Delay_GetCycleCount(&started)) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 5U, 0x80U);
        return;
    }
    ADC_CFGR = ADC_JQDIS | ADC_TIM3_TRGO;
    ADC_SQR1 = 1U | (17U << 6U) | (16U << 12U);
    ADC_ISR = EOC | EOS | OVR;
    sample = 0U;
    state = ADC_BUSY;
    ADC_CR |= ADSTART;
    TIMER3->cr2 = 2U << 4U;
    TIMER3->cr1 = TIMER_CEN;
}

void Adc_MainFunction(void)
{
    if (stopping || state != ADC_BUSY) {
        return;
    }
    uint32 flags = ADC_ISR;
    uint32 now;
    bool end = periodUs == 0U || sample == ADC_GROUP_SAMPLES - 1U;
    bool ready = (flags & EOC) != 0U;
    bool missed = ready && (((flags & EOS) != 0U) != end);
    if ((flags & OVR) != 0U || missed || !Delay_GetCycleCount(&now) ||
        ((periodUs != 0U || !ready) && (uint32)(now - started) >
         (SystemCoreClock / 1000000U) * (periodUs + 1000U))) {
        bool stopped = Adc_Stop();
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 0x80U, stopped ? 0x80U : 0x81U);
        return;
    }
    if (!ready) { return; }
    staging[sample] = (uint16)ADC_DR;
    if ((ADC_ISR & OVR) != 0U) {
        (void)Adc_Stop();
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 0x80U, 0x80U);
        return;
    }
    if (sample == 0U) {
        ++sample;
        started = now;
        if (periodUs == 0U) { Adc_StartSample(); }
        return;
    }
    if (periodUs != 0U && !Adc_Stop()) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 0x80U, 0x81U);
        return;
    }
    uint32 key = SchM_Enter();
    target[0] = staging[0];
    target[1] = staging[1];
    state = ADC_STREAM_COMPLETED;
    SchM_Exit(key);
    if (notify) {
        callback();
    }
}

Adc_StatusType Adc_GetGroupStatus(Adc_GroupType group)
{
    return Adc_Check(group, 9U) ? state : ADC_IDLE;
}

Std_ReturnType Adc_ReadGroup(Adc_GroupType group, Adc_ValueGroupType *values)
{
    if (!Adc_Check(group, 4U)) { return E_NOT_OK; }
    if (values == NULL) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, 4U, 0x14U);
        return E_NOT_OK;
    }
    uint32 key = SchM_Enter();
    Adc_StatusType observed = state;
    if (observed == ADC_STREAM_COMPLETED) {
        values[0] = target[0];
        values[1] = target[1];
        state = ADC_IDLE;
    }
    SchM_Exit(key);
    if (observed == ADC_IDLE) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 4U, 0x0CU);
    }
    return observed == ADC_STREAM_COMPLETED ? E_OK : E_NOT_OK;
}

Adc_StreamNumSampleType Adc_GetStreamLastPointer(Adc_GroupType group, Adc_ValueGroupType **last)
{
    if (last != NULL) { *last = NULL; }
    if (!Adc_Check(group, 0x0BU)) { return 0U; }
    if (last == NULL) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, 0x0BU, 0x14U);
        return 0U;
    }
    uint32 key = SchM_Enter();
    Adc_StatusType observed = state;
    if (observed == ADC_STREAM_COMPLETED) {
        *last = target;
        state = ADC_IDLE;
    }
    SchM_Exit(key);
    if (observed == ADC_IDLE) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 0x0BU, 0x0CU);
    }
    return observed == ADC_STREAM_COMPLETED ? 1U : 0U;
}

void Adc_EnableGroupNotification(Adc_GroupType group)
{
    if (Adc_Check(group, 7U)) {
        if (callback != NULL) {
            notify = true;
        } else {
            (void)Det_ReportError(ADC_MODULE_ID, 0U, 7U, 0x18U);
        }
    }
}

void Adc_DisableGroupNotification(Adc_GroupType group)
{
    if (Adc_Check(group, 8U)) {
        notify = false;
    }
}

void Adc_DeInit(void)
{
    if (!Adc_Check(0U, 1U)) {
        return;
    }
    if (state == ADC_BUSY) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 1U, 0x0BU);
        return;
    }
    ADC_CR |= ADDIS;
    if (!Mcu_RegWait(&ADC_CR, ADEN, 0U)) {
        (void)Det_ReportRuntimeError(ADC_MODULE_ID, 0U, 1U, 0x80U);
        return;
    }
    if (periodUs != 0U) {
        MCU_RCC_APB1ENR1 &= ~TIM3_GATE;
        periodUs = 0U;
    }
    ADC_CCR = 0U;
    ADC_CR = DEEPPWD;
    RCC_AHB1ENR &= ~ADC_GATE;
    initialized = false;
    target = NULL;
    state = ADC_IDLE;
}

void Adc_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(ADC_MODULE_ID, 0U, 0x0AU, 0x14U);
        return;
    }
    *info = (Std_VersionInfoType){0U, ADC_MODULE_ID, 1U, 0U, 0U};
}
