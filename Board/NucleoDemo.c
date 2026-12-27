#include "Driver_Cfg.h"
#include "NucleoDemo.h"
#include "Cdd_Vcp.h"
#include "Delay.h"
#include "Det.h"
#include "Dio.h"
#include "Gpt.h"
#include "Icu.h"
#include "Mcu.h"
#include "NucleoConsole.h"
#include "Port.h"

static volatile struct {
    Mcu_ClockInfoType clocks;
    uint32 resetRaw;
    Mcu_ClockResultType error;
    Mcu_ClockResultType fallback;
    uint32 uartClockHz;
    Uart_ResultType uartResult;
    uint32 buttonPresses;
} mcuBootReport;

static volatile uint32 milliseconds;
static const Dio_ChannelType leds[] = {
    DioConf_DioChannel_LD1, DioConf_DioChannel_LD2, DioConf_DioChannel_LD3
};

static void Tick(void) { ++milliseconds; }

static _Noreturn void Stop(void)
{
    Dio_WriteChannel(DioConf_DioChannel_LD3, STD_HIGH);
    for (;;) {}
}

void NucleoDemo_Init(void)
{
    const Gpt_ConfigType timers = {.channel = {
        {GPT_CH_MODE_CONTINUOUS, Tick}, {GPT_CH_MODE_ONESHOT, NULL}
    }};
    const Icu_ConfigType button = {.edge = ICU_FALLING_EDGE};
    mcuBootReport.clocks = Mcu_GetClockInfo();
    mcuBootReport.resetRaw = Mcu_GetResetRawValue();
    mcuBootReport.error = Mcu_GetLastClockError();
    mcuBootReport.fallback = Mcu_GetFallbackResult();

    uint32 errorsBeforeInit = Det_GetCount();
    Port_Init(&Port_Config);
    if (!Delay_Init()) {
        Stop();
    }
    Gpt_Init(&timers);
    Gpt_EnableNotification(GptConf_GptChannel_Tick);
    Gpt_StartTimer(GptConf_GptChannel_Tick, BOARD_TICK_US);
    Icu_Init(&button);
    Icu_EnableEdgeDetection(IcuConf_IcuChannel_B2);
    if (Det_GetCount() != errorsBeforeInit) {
        Stop();
    }
    mcuBootReport.uartResult = Cdd_Vcp_Init(BOARD_BAUD);
    mcuBootReport.uartClockHz = Mcu_GetUsart3ClockHz();
    if (mcuBootReport.uartResult == UART_OK) {
        (void)Nucleo_WriteText("NUCLEO-H7S3L8 USART3 ready\r\n");
    }
}

_Noreturn void NucleoDemo_Run(void)
{
    uint32 last = milliseconds;
    uint32 edge = 0U;
    bool debounce = false;
    uint8 phase = 0U;
    Dio_WriteChannel(leds[0], STD_HIGH);
    for (;;) {
        uint8 byte;
        Cdd_Vcp_MainFunction();
        if (Cdd_Vcp_GetStats().txPending < CDD_VCP_CAPACITY && Cdd_Vcp_Read(&byte) == E_OK) {
            (void)Cdd_Vcp_Write(&byte, 1U);
        }
        uint32 now = milliseconds;
        if ((uint32)(now - last) >= BOARD_STEP_MS) {
            last += BOARD_STEP_MS;
            phase = (phase + 1U) % 6U;
            Dio_WriteChannel(leds[phase % 3U], phase < 3U ? STD_HIGH : STD_LOW);
        }
        if (Icu_GetInputState(IcuConf_IcuChannel_B2) == ICU_ACTIVE) {
            debounce = true;
            edge = now;
        }
        if (debounce && (uint32)(now - edge) >= BOARD_DEBOUNCE_MS) {
            debounce = false;
            if (Dio_ReadChannel(DioConf_DioChannel_B2) == STD_LOW) {
                ++mcuBootReport.buttonPresses;
            }
        }
    }
}
