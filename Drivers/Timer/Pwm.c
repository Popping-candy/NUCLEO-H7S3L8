#include "Driver_Cfg.h"
#include "Pwm.h"
#include "Timer_Reg.h"
#include "SchM.h"
#include "Mcal_Irq.h"
#include "Det.h"
#include "Port_Drv.h"
#include "Gpio_Reg.h"

#define TIM4_GATE (1UL << 2U)
#define TIM_ARPE (1UL << 7U)
#define TIM_UDIS (1UL << 1U)
#define TIM_CC2E (1UL << 4U)
#define TIM_PWM1_PRELOAD ((6UL << 12U) | (1UL << 11U))
#define TIM4_IRQ 53U
#define PWM_EVENTS (TIMER_UPDATE | (1U << 2U))
static uint16 periodUs;
static void (*callback)(void);
static volatile bool notify;
static volatile Pwm_EdgeNotificationType requested;
static volatile Pwm_OutputStateType previous;

static bool Pwm_Check(uint8 ch, uint8 api)
{
    if (periodUs == 0U || ch != PwmConf_PwmChannel_LD2) {
        (void)Det_ReportError(PWM_MODULE_ID, 0U, api, periodUs == 0U ? 0x11U : 0x12U);
        return false;
    }
    return true;
}

static void Pwm_Update(uint16 period, uint16 duty)
{
    /* Prevent an overflow from latching only half of the ARR/CCR pair. */
    TIMER4->cr1 |= TIM_UDIS;
    TIMER4->arr = period - 1U;
    TIMER4->ccr2 = ((uint32)period * duty + 0x4000U) >> 15U;
    TIMER4->cr1 &= ~TIM_UDIS;
    periodUs = period;
}

void Pwm_Init(const Pwm_ConfigType *config)
{
    static const Port_AlternatePinConfigType ld2 = {
        BOARD_PIN_LD2, 2U, PORT_PULL_NONE, PORT_SPEED_LOW, PORT_OUTPUT_PUSH_PULL
    };
    uint32 hz = Mcu_GetTimerClockHz();
    if (periodUs != 0U || config == NULL || !Timer_ClockValid(hz) ||
        config->periodUs < 2U || config->duty > PWM_FULL_DUTY) {
        (void)Det_ReportError(PWM_MODULE_ID, 0U, 0U, periodUs != 0U ? 0x14U : 0x10U);
        return;
    }
    uint32 key = SchM_Enter();
    if ((MCU_RCC_APB1ENR1 & TIM4_GATE) != 0U) {
        SchM_Exit(key);
        (void)Det_ReportRuntimeError(PWM_MODULE_ID, 0U, 0U, 0x80U);
        return;
    }
    MCU_RCC_APB1ENR1 |= TIM4_GATE;
    (void)MCU_RCC_APB1ENR1;
    MCU_RCC_APB1RSTR1 |= TIM4_GATE;
    (void)MCU_RCC_APB1RSTR1;
    MCU_RCC_APB1RSTR1 &= ~TIM4_GATE;
    TIMER4->cr1 = TIM_ARPE;
    TIMER4->smcr = 0U;
    TIMER4->dier = 0U;
    TIMER4->ccer = 0U;
    TIMER4->ccmr1 = TIM_PWM1_PRELOAD;
    TIMER4->psc = hz / TIMER_HZ - 1U;
    Pwm_Update(config->periodUs, config->duty);
    if (Timer_Load(TIMER4) && Port_DrvConfigureOwned(&ld2, 1U, PORT_PWM)) {
        notify = false;
        callback = config->notification;
        TIMER4->ccer = TIM_CC2E;
        TIMER4->cr1 |= TIMER_CEN;
    } else {
        periodUs = 0U;
        MCU_RCC_APB1ENR1 &= ~TIM4_GATE;
        (void)Det_ReportRuntimeError(PWM_MODULE_ID, 0U, 0U, 0x80U);
    }
    SchM_Exit(key);
}

static void Pwm_Change(uint8 ch, uint8 api, uint16 period, uint16 duty)
{
    uint32 key = SchM_Enter();
    if (Pwm_Check(ch, api)) {
        if (api == 2U) {
            period = periodUs;
        }
        if (period < 2U || duty > PWM_FULL_DUTY || (notify && period < PWM_NOTIFY_MIN_PERIOD_US)) {
            (void)Det_ReportError(PWM_MODULE_ID, 0U, api, 0x80U);
        } else {
            Pwm_Update(period, duty);
        }
    }
    SchM_Exit(key);
}

void Pwm_SetDutyCycle(Pwm_ChannelType ch, uint16 duty) { Pwm_Change(ch, 2U, 0U, duty); }

void Pwm_SetPeriodAndDuty(Pwm_ChannelType ch, Pwm_PeriodType period, uint16 duty)
{
    Pwm_Change(ch, 3U, period, duty);
}

void Pwm_SetOutputToIdle(Pwm_ChannelType ch)
{
    uint32 key = SchM_Enter();
    if (Pwm_Check(ch, 4U)) {
        Pwm_Update(periodUs, 0U);
        /* Force idle without presenting the software UG as a physical edge. */
        TIMER4->dier = 0U;
        previous = PWM_LOW;
        if (!Timer_Load(TIMER4)) {
            (void)Det_ReportRuntimeError(PWM_MODULE_ID, 0U, 4U, 0x80U);
        }
        if (notify) { TIMER4->dier = PWM_EVENTS; }
    }
    SchM_Exit(key);
}

Pwm_OutputStateType Pwm_GetOutputState(Pwm_ChannelType ch)
{
    return Pwm_Check(ch, 5U) && (Gpio_RegReadInputs(GPIO_PORT_D) & (1U << 13U)) != 0U
           ? PWM_HIGH : PWM_LOW;
}

void Pwm_EnableNotification(Pwm_ChannelType ch, Pwm_EdgeNotificationType edge)
{
    uint32 key = SchM_Enter();
    if (Pwm_Check(ch, 7U)) {
        if ((uint32)edge > PWM_BOTH_EDGES || callback == NULL || periodUs < PWM_NOTIFY_MIN_PERIOD_US) {
            (void)Det_ReportError(PWM_MODULE_ID, 0U, 7U, 0x80U);
        } else {
            TIMER4->dier = 0U;
            TIMER4->sr = 0U;
            requested = edge;
            previous = Pwm_GetOutputState(ch);
            notify = true;
            Mcal_SetIrq(TIM4_IRQ, true);
            TIMER4->dier = PWM_EVENTS;
        }
    }
    SchM_Exit(key);
}

void Pwm_DisableNotification(Pwm_ChannelType ch)
{
    uint32 key = SchM_Enter();
    if (Pwm_Check(ch, 6U)) {
        notify = false;
        TIMER4->dier = 0U;
        TIMER4->sr = 0U;
        Mcal_SetIrq(TIM4_IRQ, false);
    }
    SchM_Exit(key);
}

void TIM4_IRQHandler(void)
{
    uint32 key = SchM_Enter();
    void (*call)(void) = NULL;
    if (notify) {
        uint32 flags = TIMER4->sr & PWM_EVENTS;
        TIMER4->sr = ~flags;
        /* UIF and CC2IF may both fire at 0/100%. Qualify on actual pin transitions. */
        Pwm_OutputStateType level = Pwm_GetOutputState(PwmConf_PwmChannel_LD2);
        if (flags != 0U && level != previous) {
            previous = level;
            if (requested == PWM_BOTH_EDGES ||
                requested == (level == PWM_HIGH ? PWM_RISING_EDGE : PWM_FALLING_EDGE)) {
                call = callback;
            }
        }
    }
    SchM_Exit(key);
    if (call != NULL) { call(); }
    __asm volatile ("dsb" ::: "memory");
}

void Pwm_DeInit(void)
{
    if (Pwm_Check(0U, 1U)) {
        uint32 key = SchM_Enter();
        Pwm_DisableNotification(0U);
        Pwm_SetOutputToIdle(0U);
        callback = NULL;
        TIMER4->cr1 = 0U;
        TIMER4->ccer = 0U;
        MCU_RCC_APB1ENR1 &= ~TIM4_GATE;
        Port_DrvRelease(PORT_PWM);
        periodUs = 0U;
        SchM_Exit(key);
    }
}

void Pwm_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(PWM_MODULE_ID, 0U, 8U, 0x15U);
        return;
    }
    *info = (Std_VersionInfoType){0U, PWM_MODULE_ID, 1U, 0U, 0U};
}
