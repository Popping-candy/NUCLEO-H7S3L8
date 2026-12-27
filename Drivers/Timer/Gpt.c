#include "Gpt.h"
#include "Timer_Reg.h"
#include "Det.h"
#include "SchM.h"
#include "Mcal_Irq.h"

#define GPT_E_UNINIT 0x0AU
#define GPT_E_BUSY 0x0BU
#define GPT_E_ALREADY_INITIALIZED 0x0DU
#define GPT_E_INIT_FAILED 0x0EU
#define GPT_E_PARAM_CHANNEL 0x14U
#define GPT_E_PARAM_VALUE 0x15U
#define GPT_E_PARAM_POINTER 0x16U
#define GPT_GATES 0x09U

typedef struct {
    Gpt_ChannelConfig config;
    uint32 target;
    uint32 elapsed;
    bool running;
    bool notify;
} Gpt_State;

static Timer_Regs *const timers[] = {TIMER2, TIMER5};
static const uint8 irq[] = {51U, 54U};
static Gpt_State states[GPT_CHANNEL_COUNT];
static bool initialized;

static void Gpt_Error(uint8 api, uint8 error)
{
    (void)Det_ReportError(GPT_MODULE_ID, 0U, api, error);
}

static bool Gpt_Check(uint8 ch, uint8 api)
{
    if (!initialized || ch >= GPT_CHANNEL_COUNT) {
        Gpt_Error(api, initialized ? GPT_E_PARAM_CHANNEL : GPT_E_UNINIT);
        return false;
    }
    return true;
}

void Gpt_Init(const Gpt_ConfigType *config)
{
    uint32 hz = Mcu_GetTimerClockHz();
    if (initialized) {
        Gpt_Error(1U, GPT_E_ALREADY_INITIALIZED);
        return;
    }
    if (config == NULL || !Timer_ClockValid(hz)) {
        Gpt_Error(1U, GPT_E_INIT_FAILED);
        return;
    }
    for (uint8 i = 0U; i < GPT_CHANNEL_COUNT; ++i) {
        if ((uint32)config->channel[i].mode > GPT_CH_MODE_ONESHOT) {
            Gpt_Error(1U, GPT_E_INIT_FAILED);
            return;
        }
    }
    uint32 key = SchM_Enter();
    MCU_RCC_APB1ENR1 |= GPT_GATES;
    (void)MCU_RCC_APB1ENR1;
    for (uint8 i = 0U; i < GPT_CHANNEL_COUNT; ++i) {
        states[i] = (Gpt_State){.config = config->channel[i]};
        timers[i]->cr1 = 0U;
        timers[i]->dier = 0U;
        timers[i]->smcr = 0U;
        timers[i]->sr = 0U;
        timers[i]->psc = hz / TIMER_HZ - 1U;
        Mcal_SetIrq(irq[i], true);
    }
    initialized = true;
    SchM_Exit(key);
}

void Gpt_DeInit(void)
{
    uint32 key = SchM_Enter();
    if (!initialized) {
        Gpt_Error(2U, GPT_E_UNINIT);
    } else if (states[0].running || states[1].running) {
        (void)Det_ReportRuntimeError(GPT_MODULE_ID, 0U, 2U, GPT_E_BUSY);
    } else {
        for (uint8 i = 0U; i < GPT_CHANNEL_COUNT; ++i) {
            Mcal_SetIrq(irq[i], false);
            timers[i]->dier = 0U;
            states[i] = (Gpt_State){0};
        }
        MCU_RCC_APB1RSTR1 |= GPT_GATES;
        (void)MCU_RCC_APB1RSTR1;
        MCU_RCC_APB1RSTR1 &= ~GPT_GATES;
        MCU_RCC_APB1ENR1 &= ~GPT_GATES;
        initialized = false;
    }
    SchM_Exit(key);
}

void Gpt_StartTimer(Gpt_ChannelType ch, Gpt_ValueType ticks)
{
    uint32 key = SchM_Enter();
    if (!Gpt_Check(ch, 5U)) {
        SchM_Exit(key);
        return;
    }
    Timer_Regs *timer = timers[ch];
    Gpt_State *state = &states[ch];
    if (ticks < GPT_MIN_TICKS) {
        Gpt_Error(5U, GPT_E_PARAM_VALUE);
    } else if (state->running) {
        (void)Det_ReportRuntimeError(GPT_MODULE_ID, 0U, 5U, GPT_E_BUSY);
    } else {
        timer->cr1 = state->config.mode == GPT_CH_MODE_ONESHOT ? TIMER_OPM : 0U;
        timer->dier = 0U;
        timer->arr = ticks - 1U;
        if (Timer_Load(timer)) {
            state->target = ticks;
            state->elapsed = 0U;
            state->running = true;
            timer->dier = TIMER_UPDATE;
            timer->cr1 |= TIMER_CEN;
        } else {
            (void)Det_ReportRuntimeError(GPT_MODULE_ID, 0U, 5U, 0x80U);
        }
    }
    SchM_Exit(key);
}

static uint32 Gpt_Sample(uint8 ch)
{
    const Gpt_State *state = &states[ch];
    if (!state->running) {
        return state->elapsed;
    }
    uint32 count = timers[ch]->cnt;
    /* OPM may have stopped while its IRQ is still pending. */
    if (state->config.mode == GPT_CH_MODE_ONESHOT && (timers[ch]->sr & TIMER_UPDATE) != 0U) {
        return state->target;
    }
    return count;
}

void Gpt_StopTimer(Gpt_ChannelType ch)
{
    uint32 key = SchM_Enter();
    if (Gpt_Check(ch, 6U) && states[ch].running) {
        timers[ch]->cr1 &= ~TIMER_CEN;
        timers[ch]->dier = 0U;
        states[ch].elapsed = Gpt_Sample(ch);
        timers[ch]->sr = 0U;
        states[ch].running = false;
    }
    SchM_Exit(key);
}

Gpt_ValueType Gpt_GetTimeElapsed(Gpt_ChannelType ch)
{
    uint32 key = SchM_Enter();
    uint32 value = Gpt_Check(ch, 3U) ? Gpt_Sample(ch) : 0U;
    SchM_Exit(key);
    return value;
}

Gpt_ValueType Gpt_GetTimeRemaining(Gpt_ChannelType ch)
{
    uint32 key = SchM_Enter();
    uint32 value = Gpt_Check(ch, 4U) ? states[ch].target - Gpt_Sample(ch) : 0U;
    SchM_Exit(key);
    return value;
}

static void Gpt_SetNotification(uint8 ch, uint8 api, bool enable)
{
    uint32 key = SchM_Enter();
    if (Gpt_Check(ch, api)) {
        if (states[ch].config.notification == NULL) {
            Gpt_Error(api, GPT_E_PARAM_CHANNEL);
        } else {
            states[ch].notify = enable;
        }
    }
    SchM_Exit(key);
}

void Gpt_EnableNotification(Gpt_ChannelType ch) { Gpt_SetNotification(ch, 7U, true); }
void Gpt_DisableNotification(Gpt_ChannelType ch) { Gpt_SetNotification(ch, 8U, false); }

static void Gpt_Interrupt(uint8 ch)
{
    Gpt_NotificationType callback = NULL;
    uint32 key = SchM_Enter();
    Gpt_State *state = &states[ch];
    if (initialized && (timers[ch]->sr & TIMER_UPDATE) != 0U) {
        timers[ch]->sr = 0U;
        if (state->running) {
            if (state->config.mode == GPT_CH_MODE_ONESHOT) {
                timers[ch]->dier = 0U;
                state->running = false;
                state->elapsed = state->target;
            }
            if (state->notify) {
                callback = state->config.notification;
            }
        }
    }
    SchM_Exit(key);
    if (callback != NULL) {
        callback();
    }
    __asm volatile ("dsb" ::: "memory");
}

void TIM2_IRQHandler(void) { Gpt_Interrupt(0U); }
void TIM5_IRQHandler(void) { Gpt_Interrupt(1U); }

void Gpt_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info != NULL) {
        *info = (Std_VersionInfoType){0U, GPT_MODULE_ID, 1U, 0U, 0U};
    } else {
        Gpt_Error(0U, GPT_E_PARAM_POINTER);
    }
}
