#include "Ocu.h"
#include "Timer_Reg.h"
#include "Det.h"
#include "SchM.h"
#include "Mcal_Irq.h"

#define TIM15 ((Timer_Regs *)0x42004000U)
#define TIM15_GATE (1U << 16U)
#define TIM15_IRQ 116U
#define RCC_APB2ENR MCU_REG32(0x58024550U)
#define RCC_APB2RSTR MCU_REG32(0x58024498U)

typedef struct {
    void (*callback)(void);
    bool running;
    bool notify;
} Ocu_State;
static Ocu_State channels[OCU_CHANNEL_COUNT];
static bool initialized;

static void Ocu_Error(uint8 api, uint8 error)
{
    (void)Det_ReportError(OCU_MODULE_ID, 0U, api, error);
}

static bool Ocu_Check(Ocu_ChannelType ch, uint8 api)
{
    if (!initialized || ch >= OCU_CHANNEL_COUNT) {
        Ocu_Error(api, initialized ? 3U : 2U);
        return false;
    }
    return true;
}

static void Ocu_Reset(void)
{
    RCC_APB2RSTR |= TIM15_GATE;
    (void)RCC_APB2RSTR;
    RCC_APB2RSTR &= ~TIM15_GATE;
}

void Ocu_Init(const Ocu_ConfigType *config)
{
    Mcu_ClockInfoType clocks = Mcu_GetClockInfo();
    uint32 hz = clocks.ahbHz;
    if (initialized || config == NULL || Mcu_GetTimerClockHz() == 0U ||
        !Timer_ClockValid(hz) || (hz != clocks.apb2Hz && hz != clocks.apb2Hz * 2U)) {
        Ocu_Error(0U, initialized ? 7U : 0x0BU);
        return;
    }
    uint32 key = SchM_Enter();
    if ((RCC_APB2ENR & TIM15_GATE) != 0U) {
        SchM_Exit(key);
        Ocu_Error(0U, 0x0BU);
        return;
    }
    RCC_APB2ENR |= TIM15_GATE;
    (void)RCC_APB2ENR;
    Ocu_Reset();
    TIM15->psc = hz / OCU_COUNTER_HZ - 1U;
    TIM15->arr = UINT16_MAX;
    /* Output compare, frozen. CCR writes take effect without waiting for an update. */
    TIM15->ccr1 = config->channels[0].threshold;
    TIM15->ccr2 = config->channels[1].threshold;
    if (!Timer_Load(TIM15)) {
        RCC_APB2ENR &= ~TIM15_GATE;
        SchM_Exit(key);
        (void)Det_ReportRuntimeError(OCU_MODULE_ID, 0U, 0U, 0x80U);
        return;
    }
    for (uint8 i = 0U; i < OCU_CHANNEL_COUNT; ++i) {
        channels[i] = (Ocu_State){.callback = config->channels[i].notification};
    }
    Mcal_SetIrq(TIM15_IRQ, true);
    TIM15->cr1 = TIMER_CEN;
    initialized = true;
    SchM_Exit(key);
}

void Ocu_DeInit(void)
{
    uint32 key = SchM_Enter();
    if (Ocu_Check(0U, 1U)) {
        if (channels[0].running || channels[1].running) {
            Ocu_Error(1U, 4U);
        } else {
            TIM15->dier = 0U;
            Mcal_SetIrq(TIM15_IRQ, false);
            Ocu_Reset();
            RCC_APB2ENR &= ~TIM15_GATE;
            initialized = false;
        }
    }
    SchM_Exit(key);
}

static uint32 Ocu_Flag(Ocu_ChannelType ch) { return 2U << ch; }

static void Ocu_Arm(Ocu_ChannelType ch)
{
    uint32 flag = Ocu_Flag(ch);
    TIM15->dier &= ~flag;
    TIM15->sr = ~flag;
    if (channels[ch].running && channels[ch].notify) { TIM15->dier |= flag; }
}

Std_ReturnType Ocu_StartChannel(Ocu_ChannelType ch)
{
    Std_ReturnType result = E_NOT_OK;
    uint32 key = SchM_Enter();
    if (Ocu_Check(ch, 2U)) {
        if (channels[ch].running) {
            (void)Det_ReportRuntimeError(OCU_MODULE_ID, 0U, 2U, 9U);
        } else {
            channels[ch].running = true;
            Ocu_Arm(ch);
            result = E_OK;
        }
    }
    SchM_Exit(key);
    return result;
}

void Ocu_StopChannel(Ocu_ChannelType ch)
{
    uint32 key = SchM_Enter();
    if (Ocu_Check(ch, 3U) && channels[ch].running) {
        channels[ch].running = false;
        Ocu_Arm(ch);
    }
    SchM_Exit(key);
}

Ocu_ValueType Ocu_GetCounter(Ocu_ChannelType ch)
{
    return Ocu_Check(ch, 6U) ? (uint16)TIM15->cnt : 0U;
}

static Ocu_ReturnType Ocu_Program(Ocu_ChannelType ch, uint16 reference, uint16 target)
{
    volatile uint32 *compare = ch == 0U ? &TIM15->ccr1 : &TIM15->ccr2;
    *compare = target;
    uint16 now = (uint16)TIM15->cnt;
    /* Subtraction in the 16-bit timer domain also covers a wrap. In the
     * equality race, conservatively report no remaining scheduling margin. */
    return (uint16)(now - reference) < (uint16)(target - reference)
           ? OCU_CM_IN_REF_INTERVAL : OCU_CM_OUT_REF_INTERVAL;
}

Ocu_ReturnType Ocu_SetAbsoluteThreshold(Ocu_ChannelType ch, Ocu_ValueType reference, Ocu_ValueType target)
{
    uint32 key = SchM_Enter();
    Ocu_ReturnType result = OCU_CM_OUT_REF_INTERVAL;
    if (Ocu_Check(ch, 7U)) { result = Ocu_Program(ch, reference, target); }
    SchM_Exit(key);
    return result;
}

Ocu_ReturnType Ocu_SetRelativeThreshold(Ocu_ChannelType ch, Ocu_ValueType delta)
{
    uint32 key = SchM_Enter();
    Ocu_ReturnType result = OCU_CM_OUT_REF_INTERVAL;
    if (Ocu_Check(ch, 8U)) {
        uint16 reference = (uint16)TIM15->cnt;
        result = Ocu_Program(ch, reference, (uint16)(reference + delta));
    }
    SchM_Exit(key);
    return result;
}

static void Ocu_Notification(Ocu_ChannelType ch, bool enable, uint8 api)
{
    uint32 key = SchM_Enter();
    if (Ocu_Check(ch, api)) {
        if (channels[ch].callback == NULL) {
            Ocu_Error(api, 6U);
        } else if (channels[ch].notify != enable) {
            channels[ch].notify = enable;
            Ocu_Arm(ch);
        }
    }
    SchM_Exit(key);
}

void Ocu_EnableNotification(Ocu_ChannelType ch) { Ocu_Notification(ch, true, 11U); }
void Ocu_DisableNotification(Ocu_ChannelType ch) { Ocu_Notification(ch, false, 10U); }

void TIM15_IRQHandler(void)
{
    for (uint8 i = 0U; i < OCU_CHANNEL_COUNT; ++i) {
        uint32 key = SchM_Enter();
        void (*call)(void) = NULL;
        uint32 flag = Ocu_Flag(i);
        if (initialized && (TIM15->sr & TIM15->dier & flag) != 0U) {
            TIM15->sr = ~flag;
            call = channels[i].callback;
        }
        SchM_Exit(key);
        if (call != NULL) { call(); }
    }
    __asm volatile ("dsb" ::: "memory");
}

void Ocu_SetPinState(Ocu_ChannelType ch, Ocu_PinStateType state)
{
    (void)state;
    if (Ocu_Check(ch, 4U)) { Ocu_Error(4U, 10U); }
}

void Ocu_SetPinAction(Ocu_ChannelType ch, Ocu_PinActionType action)
{
    (void)action;
    if (Ocu_Check(ch, 5U)) { Ocu_Error(5U, 10U); }
}

void Ocu_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) { Ocu_Error(9U, 8U); return; }
    *info = (Std_VersionInfoType){0U, OCU_MODULE_ID, 1U, 0U, 0U};
}
