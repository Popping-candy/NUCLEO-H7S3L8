#include "Icu.h"
#include "Port_Drv.h"
#include "Driver_Cfg.h"
#include "Det.h"
#include "Mcu_Reg.h"
#include "Mcal_Irq.h"
#include "SchM.h"
#include "Timer_Reg.h"

#define SBS_EXTICR3 MCU_REG32(0x5800053CU)
#define RCC_APB4ENR MCU_REG32(0x58024554U)
#define EXTI_RTSR1 MCU_REG32(0x58000000U)
#define EXTI_FTSR1 MCU_REG32(0x58000004U)
#define EXTI_IMR1 MCU_REG32(0x58000080U)
#define EXTI_PR1 MCU_REG32(0x58000088U)
#define B2_LINE (1U << 13U)
#define B2_IRQ 29U
static bool initialized;
static volatile bool active;
static volatile bool notify;
static void (*callback)(void);

/* TIM12 CH1 uses the internal HSI/1024 route. TI1FP1 latches CCR1 and
 * resets the counter, so overcapture still leaves a complete last period. */
#define TIM12 ((Timer_Regs *)0x40001800U)
#define TIM12_TISEL MCU_REG32(0x4000185CU)
#define TIM12_GATE (1U << 6U)
#define CC1IF (1U << 1U)
#define CC1OF (1U << 9U)
#define CC2IF (1U << 2U)
#define CC2OF (1U << 10U)
#define CC2_FALLING ((1U << 4U) | (1U << 5U))
#define HSI_DUTY IcuConf_IcuChannel_Duty
#define TIM12_IRQ 113U
#define TI1FP1 (5U << 4U)
#define TI1F_ED (4U << 4U)
#define CC1E 1U
#define CC1P (1U << 1U)
#define CC1NP (1U << 3U)
#define HSI_PERIOD IcuConf_IcuChannel_Hsi
#define HSI_TIMESTAMP IcuConf_IcuChannel_Timestamp
#define HSI_COUNT IcuConf_IcuChannel_Counter
static volatile Icu_ChannelType owner; /* 0 = unused. EXTI13 never owns TIM12. */
static volatile bool primed, measurementActive;
static volatile uint16 highTime;
static volatile Icu_DutyCycleType duty;
static uint16 measurement;
static Icu_ActivationType stampEdge, countEdge;
static uint16 savedCount;
static volatile struct {
    Icu_ValueType *buffer;
    Icu_IndexType index, length;
    uint16 interval, pending;
    void (*callback)(void);
    bool circular, notify;
} stamp;

static bool Icu_Channel(Icu_ChannelType ch, Icu_ChannelType expected, uint8 api)
{
    if (!initialized || ch != expected) {
        (void)Det_ReportError(ICU_MODULE_ID, 0U, api, initialized ? 0x0BU : 0x14U);
        return false;
    }
    return true;
}

static void Icu_ReleaseTimer(void)
{
    TIM12->dier = 0U;
    TIM12->cr1 = 0U;
    TIM12->ccer = 0U;
    if (owner == HSI_TIMESTAMP || owner == HSI_DUTY) {
        Mcal_SetIrq(TIM12_IRQ, false);
        stamp.buffer = NULL;
    }
    MCU_RCC_APB1RSTR1 |= TIM12_GATE;
    (void)MCU_RCC_APB1RSTR1;
    MCU_RCC_APB1RSTR1 &= ~TIM12_GATE;
    MCU_RCC_APB1ENR1 &= ~TIM12_GATE;
    owner = 0U;
    measurementActive = false;
    measurement = 0U;
    duty = (Icu_DutyCycleType){0U, 0U};
}

static bool Icu_ClaimTimer(Icu_ChannelType ch, uint8 api)
{
    uint32 hz = Mcu_GetTimerClockHz();
    if (owner != 0U) {
        (void)Det_ReportError(ICU_MODULE_ID, 0U, api, 0x16U);
        return false;
    }
    if ((MCU_RCC_CR & MCU_HSIRDY) == 0U || hz == 0U || (hz % ICU_CAPTURE_HZ) != 0U ||
        (MCU_RCC_APB1ENR1 & TIM12_GATE) != 0U) {
        (void)Det_ReportRuntimeError(ICU_MODULE_ID, 0U, api, 0x80U);
        return false;
    }
    MCU_RCC_APB1ENR1 |= TIM12_GATE;
    (void)MCU_RCC_APB1ENR1;
    MCU_RCC_APB1RSTR1 |= TIM12_GATE;
    (void)MCU_RCC_APB1RSTR1;
    MCU_RCC_APB1RSTR1 &= ~TIM12_GATE;
    owner = ch;
    TIM12->psc = ch == HSI_COUNT ? 0U : hz / ICU_CAPTURE_HZ - 1U;
    TIM12->arr = UINT16_MAX;
    if (!Timer_Load(TIM12)) {
        Icu_ReleaseTimer();
        (void)Det_ReportRuntimeError(ICU_MODULE_ID, 0U, api, 0x81U);
        return false;
    }
    TIM12_TISEL = 2U;
    TIM12->ccmr1 = 1U;
    return true;
}

static uint32 Icu_Polarity(Icu_ActivationType edge)
{
    if (edge == ICU_BOTH_EDGES) { return CC1P | CC1NP; }
    return edge == ICU_FALLING_EDGE ? CC1P : 0U;
}

void Icu_StartSignalMeasurement(Icu_ChannelType ch)
{
    uint32 key = SchM_Enter();
    if (Icu_Channel(ch, ch == HSI_DUTY ? HSI_DUTY : HSI_PERIOD, 0x13U) &&
        Icu_ClaimTimer(ch, 0x13U)) {
        TIM12->smcr = TI1FP1 | 4U;
        primed = false;
        if (ch == HSI_DUTY) {
            /* CH1 rising resets CNT. CH2 captures the same TI1 on falling. */
            highTime = 0U;
            TIM12->ccmr1 = 1U | (2U << 8U);
            Mcal_SetIrq(TIM12_IRQ, true);
            TIM12->dier = CC1IF | CC2IF;
        }
        TIM12->cr1 = TIMER_CEN;
        TIM12->ccer = CC1E | (ch == HSI_DUTY ? CC2_FALLING : 0U);
    }
    SchM_Exit(key);
}

static void Icu_StopCapture(Icu_ChannelType ch, Icu_ChannelType expected, uint8 api)
{
    uint32 key = SchM_Enter();
    if (Icu_Channel(ch, expected, api)) {
        if (owner == ch) { Icu_ReleaseTimer(); }
        else { (void)Det_ReportRuntimeError(ICU_MODULE_ID, 0U, api, 0x15U); }
    }
    SchM_Exit(key);
}

void Icu_StopSignalMeasurement(Icu_ChannelType ch)
{
    Icu_StopCapture(ch, ch == HSI_DUTY ? HSI_DUTY : HSI_PERIOD, 0x14U);
}

void Icu_GetDutyCycleValues(Icu_ChannelType ch, Icu_DutyCycleType *values)
{
    uint32 key = SchM_Enter();
    if (Icu_Channel(ch, HSI_DUTY, 0x11U)) {
        if (values == NULL) {
            (void)Det_ReportError(ICU_MODULE_ID, 0U, 0x11U, 0x0AU);
        } else {
            *values = duty;
            duty = (Icu_DutyCycleType){0U, 0U};
        }
    }
    SchM_Exit(key);
}
void Icu_StopTimestamp(Icu_ChannelType ch) { Icu_StopCapture(ch, HSI_TIMESTAMP, 10U); }

void Icu_StartTimestamp(Icu_ChannelType ch, Icu_ValueType *buffer, uint16 size, uint16 interval)
{
    if (!Icu_Channel(ch, HSI_TIMESTAMP, 9U)) { return; }
    if (buffer == NULL || size == 0U || (stamp.callback != NULL && interval == 0U)) {
        uint8 error = buffer == NULL ? 0x0AU : (size == 0U ? 0x0EU : 0x18U);
        (void)Det_ReportError(ICU_MODULE_ID, 0U, 9U, error);
        return;
    }
    uint32 key = SchM_Enter();
    if (Icu_ClaimTimer(ch, 9U)) {
        stamp.buffer = buffer;
        stamp.index = 0U;
        stamp.length = size;
        stamp.interval = interval;
        stamp.pending = 0U;
        Mcal_SetIrq(TIM12_IRQ, true);
        TIM12->sr = 0U;
        TIM12->dier = CC1IF;
        TIM12->cr1 = TIMER_CEN;
        TIM12->ccer = CC1E | Icu_Polarity(stampEdge);
    }
    SchM_Exit(key);
}

Icu_IndexType Icu_GetTimestampIndex(Icu_ChannelType ch)
{
    uint32 key = SchM_Enter();
    Icu_IndexType result = Icu_Channel(ch, HSI_TIMESTAMP, 11U) ? stamp.index : 0U;
    SchM_Exit(key);
    return result;
}

static bool Icu_DutyCapture(void)
{
    uint32 flags = TIM12->sr;
    uint32 edges = flags & (CC1IF | CC2IF);
    if (edges == 0U) { return true; }
    if ((flags & (CC1OF | CC2OF)) != 0U || edges == (CC1IF | CC2IF)) { return false; }
    if (edges == CC2IF) {
        uint16 high = (uint16)TIM12->ccr2;
        if (primed) {
            if (highTime != 0U || high == 0U) { return false; }
            highTime = high;
        }
    } else {
        uint16 period = (uint16)TIM12->ccr1;
        if (primed) {
            if (highTime == 0U || highTime >= period) { return false; }
            duty = (Icu_DutyCycleType){highTime, period};
            measurementActive = true;
        }
        highTime = 0U;
        primed = true;
    }
    return (TIM12->sr & (CC1OF | CC2OF)) == 0U;
}

void TIM12_IRQHandler(void)
{
    uint32 key = SchM_Enter();
    void (*call)(void) = NULL;
    bool lost = false;
    uint8 api = 9U;
    if (owner == HSI_DUTY) {
        if (!Icu_DutyCapture()) {
            api = 0x13U;
            lost = true;
            Icu_ReleaseTimer();
        }
    } else if (owner == HSI_TIMESTAMP && (TIM12->sr & CC1IF) != 0U) {
        uint16 ticks = (uint16)TIM12->ccr1; /* Clears CC1IF */
        if ((TIM12->sr & CC1OF) != 0U) {
            /* Do not present a discontinuous sample as a complete interval. */
            Icu_ReleaseTimer();
            lost = true;
        } else {
            Icu_IndexType next = stamp.index + 1U;
            stamp.buffer[stamp.index] = ticks;
            if (stamp.interval != 0U && ++stamp.pending == stamp.interval) {
                stamp.pending = 0U;
                if (stamp.notify) { call = stamp.callback; }
            }
            stamp.index = next == stamp.length && stamp.circular ? 0U : next;
            if (stamp.index == stamp.length) { Icu_ReleaseTimer(); }
        }
    }
    SchM_Exit(key);
    if (lost) { (void)Det_ReportRuntimeError(ICU_MODULE_ID, 0U, api, 0x82U); }
    if (call != NULL) { call(); }
    __asm volatile ("dsb" ::: "memory");
}

void Icu_EnableEdgeCount(Icu_ChannelType ch)
{
    uint32 key = SchM_Enter();
    if (Icu_Channel(ch, HSI_COUNT, 13U) && owner != ch && Icu_ClaimTimer(ch, 13U)) {
        TIM12->cnt = savedCount;
        /* External clock mode 1. TI1F_ED produces a pulse on either edge. */
        TIM12->ccer = countEdge == ICU_FALLING_EDGE ? CC1P : 0U;
        TIM12->smcr = (countEdge == ICU_BOTH_EDGES ? TI1F_ED : TI1FP1) | 7U;
        TIM12->cr1 = TIMER_CEN;
    }
    SchM_Exit(key);
}

void Icu_DisableEdgeCount(Icu_ChannelType ch)
{
    uint32 key = SchM_Enter();
    if (Icu_Channel(ch, HSI_COUNT, 14U) && owner == ch) {
        TIM12->cr1 = 0U;
        savedCount = (uint16)TIM12->cnt;
        Icu_ReleaseTimer();
    }
    SchM_Exit(key);
}

void Icu_ResetEdgeCount(Icu_ChannelType ch)
{
    uint32 key = SchM_Enter();
    if (Icu_Channel(ch, HSI_COUNT, 12U)) {
        savedCount = 0U;
        if (owner == ch) { TIM12->cnt = 0U; }
    }
    SchM_Exit(key);
}

Icu_EdgeNumberType Icu_GetEdgeNumbers(Icu_ChannelType ch)
{
    uint32 key = SchM_Enter();
    uint16 result = 0U;
    if (Icu_Channel(ch, HSI_COUNT, 15U)) {
        result = owner == ch ? (uint16)TIM12->cnt : savedCount;
    }
    SchM_Exit(key);
    return result;
}

static void Icu_Sample(void)
{
    if (owner == HSI_PERIOD) {
        uint32 flags = TIM12->sr;
        if ((flags & CC1IF) != 0U) {
            uint16 ticks = (uint16)TIM12->ccr1;
            if (primed || (flags & CC1OF) != 0U) {
                measurement = ticks;
                measurementActive = true;
            }
            TIM12->sr = ~CC1OF;
            primed = true;
        }
    }
}

Icu_ValueType Icu_GetTimeElapsed(Icu_ChannelType ch)
{
    uint32 key = SchM_Enter();
    Icu_ValueType value = 0U;
    if (Icu_Channel(ch, HSI_PERIOD, 0x10U)) {
        Icu_Sample();
        value = measurement;
        measurement = 0U;
    }
    SchM_Exit(key);
    return value;
}

void Icu_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(ICU_MODULE_ID, 0U, 0x12U, 0x19U);
        return;
    }
    *info = (Std_VersionInfoType){0U, ICU_MODULE_ID, 1U, 0U, 0U};
}

static void Icu_Edge(Icu_ActivationType edge)
{
    Mcu_RegUpdate(&EXTI_RTSR1, B2_LINE, edge != ICU_FALLING_EDGE ? B2_LINE : 0U);
    Mcu_RegUpdate(&EXTI_FTSR1, B2_LINE, edge != ICU_RISING_EDGE ? B2_LINE : 0U);
    EXTI_PR1 = B2_LINE;
    active = false;
}

void Icu_Init(const Icu_ConfigType *config)
{
    if (initialized || config == NULL || (uint32)config->edge > ICU_BOTH_EDGES) {
        (void)Det_ReportError(ICU_MODULE_ID, 0U, 0U, initialized ? 0x17U : 0x0AU);
        return;
    }
    uint32 key = SchM_Enter();
    const Port_PinType b2 = BOARD_PIN_B2;
    if (!Port_DrvReserve(&b2, 1U, PORT_ICU)) {
        SchM_Exit(key);
        (void)Det_ReportRuntimeError(ICU_MODULE_ID, 0U, 0U, 0x80U);
        return;
    }
    RCC_APB4ENR |= 2U;
    (void)RCC_APB4ENR;
    EXTI_IMR1 &= ~B2_LINE;
    Mcu_RegUpdate(&SBS_EXTICR3, 0xF0U, 0x20U); /* PC13 */
    if ((SBS_EXTICR3 & 0xF0U) == 0x20U) {
        Icu_Edge(config->edge);
        stamp.callback = config->timestampNotification;
        stamp.circular = config->circularTimestamp;
        stamp.notify = false;
        stamp.index = 0U;
        stampEdge = ICU_RISING_EDGE;
        countEdge = ICU_RISING_EDGE;
        savedCount = 0U;
        callback = config->notification;
        notify = false;
        initialized = true;
        Mcal_SetIrq(B2_IRQ, true);
    } else {
        Port_DrvRelease(PORT_ICU);
        (void)Det_ReportRuntimeError(ICU_MODULE_ID, 0U, 0U, 0x80U);
    }
    SchM_Exit(key);
}

void Icu_SetActivationCondition(Icu_ChannelType ch, Icu_ActivationType edge)
{
    uint32 key = SchM_Enter();
    bool internal = ch == HSI_TIMESTAMP || ch == HSI_COUNT;
    if (Icu_Channel(ch, internal ? ch : IcuConf_IcuChannel_B2, 5U)) {
        if ((uint32)edge > ICU_BOTH_EDGES) {
            (void)Det_ReportError(ICU_MODULE_ID, 0U, 5U, 0x0CU);
        } else if (internal && owner == ch) {
            (void)Det_ReportError(ICU_MODULE_ID, 0U, 5U, 0x16U);
        } else if (ch == HSI_TIMESTAMP) {
            stampEdge = edge;
        } else if (ch == HSI_COUNT) {
            countEdge = edge;
        } else {
            Icu_Edge(edge);
        }
    }
    SchM_Exit(key);
}

void Icu_EnableEdgeDetection(Icu_ChannelType ch)
{
    if (Icu_Channel(ch, IcuConf_IcuChannel_B2, 0x16U)) {
        uint32 key = SchM_Enter();
        EXTI_PR1 = B2_LINE;
        active = false;
        EXTI_IMR1 |= B2_LINE;
        SchM_Exit(key);
    }
}

void Icu_DisableEdgeDetection(Icu_ChannelType ch)
{
    if (Icu_Channel(ch, IcuConf_IcuChannel_B2, 0x17U)) {
        uint32 key = SchM_Enter();
        EXTI_IMR1 &= ~B2_LINE;
        EXTI_PR1 = B2_LINE;
        active = false;
        SchM_Exit(key);
    }
}

static void Icu_Notification(Icu_ChannelType ch, bool enable, uint8 api)
{
    uint32 key = SchM_Enter();
    bool timestamp = ch == HSI_TIMESTAMP;
    if (Icu_Channel(ch, timestamp ? HSI_TIMESTAMP : IcuConf_IcuChannel_B2, api)) {
        if (enable && (timestamp ? stamp.callback : callback) == NULL) {
            (void)Det_ReportError(ICU_MODULE_ID, 0U, api, 0x0BU);
        } else if (timestamp) {
            stamp.notify = enable;
        } else {
            notify = enable;
        }
    }
    SchM_Exit(key);
}

void Icu_EnableNotification(Icu_ChannelType ch) { Icu_Notification(ch, true, 7U); }
void Icu_DisableNotification(Icu_ChannelType ch) { Icu_Notification(ch, false, 6U); }

Icu_InputStateType Icu_GetInputState(Icu_ChannelType ch)
{
    uint32 key = SchM_Enter();
    Icu_InputStateType result = ICU_IDLE;
    if (ch == HSI_PERIOD || ch == HSI_DUTY) {
        if (Icu_Channel(ch, ch, 8U) && owner == ch) { Icu_Sample(); }
        if (owner == ch && measurementActive) {
            measurementActive = false;
            result = ICU_ACTIVE;
        }
    } else if (Icu_Channel(ch, IcuConf_IcuChannel_B2, 8U) && active) {
        active = false;
        result = ICU_ACTIVE;
    }
    SchM_Exit(key);
    return result;
}

void EXTI13_IRQHandler(void)
{
    if ((EXTI_PR1 & EXTI_IMR1 & B2_LINE) != 0U) {
        EXTI_PR1 = B2_LINE;
        active = true;
        if (notify) {
            callback();
        }
    }
    __asm volatile ("dsb" ::: "memory");
}

void Icu_DeInit(void)
{
    if (Icu_Channel(0U, IcuConf_IcuChannel_B2, 1U)) {
        uint32 key = SchM_Enter();
        if (owner != 0U) { Icu_ReleaseTimer(); }
        Icu_DisableEdgeDetection(0U);
        EXTI_RTSR1 &= ~B2_LINE;
        EXTI_FTSR1 &= ~B2_LINE;
        Mcal_SetIrq(B2_IRQ, false);
        Port_DrvRelease(PORT_ICU);
        initialized = false;
        SchM_Exit(key);
    }
}
