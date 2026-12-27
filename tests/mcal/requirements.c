#include "Adc.h"
#include "Can.h"
#include "Crc.h"
#include "Eth.h"
#include "Fls.h"
#include "Icu.h"
#include "Pwm.h"
#include "Ocu.h"
#include "Spi.h"
#include "Wdg.h"
#include "requirements.h"
#include "Delay.h"
#include "Det.h"
#include "Dio.h"
#include "Gpt.h"
#include "Mcu.h"
#include "Port.h"
#include "SchM.h"

#define CHECK(expr) Test_Require((expr), 10000U + __LINE__)
#define REG(addr) (*(volatile uint32 *)(addr))
#define RCC_CR REG(0x58024400U)
#define RCC_CFGR REG(0x58024410U)
#define RCC_APB1ENR1 REG(0x58024548U)
#define GPIOD_MODER REG(0x58020C00U)
#define GPIOD_ODR REG(0x58020C14U)
#define LD1_MASK (1U << 10U)

static bool Last(uint16 module, uint8 api, uint8 error, Det_Kind kind)
{
    Det_Event e;
    return Det_ReadRecent(0U, &e) == E_OK && e.module == module && e.instance == 0U &&
           e.api == api && e.error == error && e.kind == kind && e.sequence == Det_GetCount();
}

static uint32 hookCount;
static Std_ReturnType Hook(uint16 module, uint8 instance, uint8 api, uint8 error)
{
    ++hookCount;
    CHECK(instance == 0U);
    CHECK(Last(module, api, error, module == DET_MODULE_ID ? DET_DEVELOPMENT : DET_RUNTIME));
    /* Nested reports stay in the ring, without invoking another hook. */
    (void)Det_ReportRuntimeError(21U, 0U, 0U, 0x80U);
    return E_OK;
}

static void Case_Det(void)
{
    CHECK(Det_ReportRuntimeError(1U, 0U, 2U, 3U) == E_OK && Det_GetCount() == 0U);
    const Det_ConfigType config = {.development = Hook, .runtime = Hook};
    Det_Init(&config);
    Det_GetVersionInfo(NULL);
    CHECK(hookCount == 1U && Det_GetCount() == 2U);
    Det_Event e;
    CHECK(Det_ReadRecent(1U, &e) == E_OK && e.module == 15U && e.api == 3U && e.error == 1U);
    Det_Start();
    CHECK(Det_ReportRuntimeError(2U, 0U, 3U, 4U) == E_OK && hookCount == 2U);
    CHECK(Last(21U, 0U, 0x80U, DET_RUNTIME));
    Det_Init(NULL);
    Det_Start();
    CHECK(Det_GetCount() == 0U && Det_ReadRecent(0U, &e) == E_NOT_OK);
}

static void Case_Versions(void)
{
    static const struct {
        void (*get)(Std_VersionInfoType *);
        uint16 module;
        uint8 api, error;
    } services[] = {
        {Det_GetVersionInfo, 15U, 3U, 1U},
        {Dio_GetVersionInfo, 120U, 0x12U, 0x20U},
        {Port_GetVersionInfo, 124U, 3U, 0x10U},
        {Gpt_GetVersionInfo, 100U, 0U, 0x16U},
        {Adc_GetVersionInfo, 123U, 0x0AU, 0x14U},
        {Can_GetVersionInfo, 80U, 7U, 1U},
        {Eth_GetVersionInfo, 88U, 0x0DU, 3U},
        {Fls_GetVersionInfo, 92U, 0x10U, 0x0AU},
        {Ocu_GetVersionInfo, 125U, 9U, 8U},
        {Pwm_GetVersionInfo, 121U, 8U, 0x15U},
        {Wdg_GetVersionInfo, 102U, 4U, 0x14U},
        {Spi_GetVersionInfo, 83U, 9U, 0x10U},
        {Icu_GetVersionInfo, 122U, 0x12U, 0x19U},
        {Mcu_GetVersionInfo, 101U, 9U, 0x10U}
    };
    Std_VersionInfoType crc = {0};
    Crc_GetVersionInfo(&crc);
    CHECK(crc.moduleID == 201U && crc.sw_major_version == 1U);
    for (uint32 i = 0U; i < sizeof services / sizeof services[0]; ++i) {
        Std_VersionInfoType v = {0};
        uint32 count = Det_GetCount();
        services[i].get(&v);
        CHECK(v.moduleID == services[i].module && v.sw_major_version == 1U);
        CHECK(Det_GetCount() == count);
        services[i].get(NULL);
        CHECK(Last(services[i].module, services[i].api, services[i].error, DET_DEVELOPMENT));
    }
}

static void Case_Errors(void)
{
    Adc_ValueGroupType sample, *last = &sample;
    CHECK(Adc_GetStreamLastPointer(0U, &last) == 0U && last == NULL &&
          Last(123U, 11U, 10U, DET_DEVELOPMENT));
    Icu_StartSignalMeasurement(1U);
    CHECK(Last(122U, 0x13U, 0x14U, DET_DEVELOPMENT));
    CHECK(Pwm_GetOutputState(0U) == PWM_LOW && Last(121U, 5U, 0x11U, DET_DEVELOPMENT));
    CHECK(Spi_GetJobResult(0U) == SPI_JOB_FAILED && Last(83U, 7U, 0x1AU, DET_DEVELOPMENT));
    CHECK(Spi_GetSequenceResult(0U) == SPI_SEQ_FAILED && Last(83U, 8U, 0x1AU, DET_DEVELOPMENT));
    CHECK(Fls_Read(0U, NULL, 1U) == E_NOT_OK && Last(92U, 7U, 5U, DET_DEVELOPMENT));
    Wdg_Init(NULL);
    CHECK(Last(102U, 0U, 0x12U, DET_DEVELOPMENT));
    CHECK(Wdg_SetMode(WDGIF_FAST_MODE) == E_NOT_OK && Last(102U, 1U, 0x10U, DET_DEVELOPMENT));
    CHECK(Adc_GetGroupStatus(0U) == ADC_IDLE && Last(123U, 9U, 10U, DET_DEVELOPMENT));
    CHECK(Can_SetControllerMode(0U, CAN_CS_STARTED) == E_NOT_OK && Last(80U, 3U, 5U, DET_DEVELOPMENT));
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_ACTIVE) == E_NOT_OK && Last(88U, 3U, 2U, DET_DEVELOPMENT));
}

static void Case_Clock(void)
{
    CHECK(Mcu_GetPllStatus() == MCU_PLL_STATUS_UNDEFINED && Last(101U, 4U, 15U, DET_DEVELOPMENT));
    CHECK(Mcu_GetResetReason() == MCU_RESET_UNDEFINED && Last(101U, 5U, 15U, DET_DEVELOPMENT));
    CHECK(Mcu_GetResetRawValue() == UINT32_MAX && Last(101U, 6U, 15U, DET_DEVELOPMENT));
    CHECK(Mcu_InitClock(MCU_CLOCK_HSI) == E_NOT_OK && Last(101U, 2U, 15U, DET_DEVELOPMENT));
    CHECK(Mcu_InitRamSection(0U) == E_NOT_OK && Last(101U, 1U, 15U, DET_DEVELOPMENT));
    Mcu_SetMode(MCU_MODE_RUN);
    CHECK(Last(101U, 8U, 15U, DET_DEVELOPMENT));
    Mcu_PerformReset();
    CHECK(Last(101U, 7U, 15U, DET_DEVELOPMENT));
    Mcu_Init(NULL);
    CHECK(Last(101U, 0U, 10U, DET_DEVELOPMENT));
    const Mcu_ConfigType onlyHsi = {.clockMask = 1U};
    Mcu_Init(&onlyHsi);
    CHECK(Mcu_InitClock(MCU_CLOCK_PLL1_192MHZ) == E_NOT_OK && Last(101U, 2U, 11U, DET_DEVELOPMENT));
    Mcu_Init(&Mcu_Config);
    for (uint32 i = 0U; i < MCU_RAM_WORDS; ++i) {
        CHECK(Mcu_Ram[0][i] == 0U && Mcu_Ram[1][i] == 0U);
        Mcu_Ram[0][i] = 0x12345678U;
    }
    CHECK(Mcu_InitRamSection(2U) == E_NOT_OK && Last(101U, 1U, 13U, DET_DEVELOPMENT));
    CHECK(Mcu_InitRamSection(1U) == E_OK);
    for (uint32 i = 0U; i < MCU_RAM_WORDS; ++i) {
        CHECK(Mcu_Ram[0][i] == 0x12345678U && Mcu_Ram[1][i] == 0xA5A5A5A5U);
    }
    CHECK(Mcu_InitRamSection(0U) == E_OK);
    for (uint32 i = 0U; i < MCU_RAM_WORDS; ++i) {
        CHECK(Mcu_Ram[0][i] == 0U && Mcu_Ram[1][i] == 0xA5A5A5A5U);
    }
    uint32 scr = REG(0xE000ED10U);
    Mcu_SetMode((Mcu_ModeType)2U);
    CHECK(Last(101U, 8U, 12U, DET_DEVELOPMENT) && REG(0xE000ED10U) == scr);
    Mcu_SetMode(MCU_MODE_SLEEP);
    CHECK(Last(101U, 8U, 0x80U, DET_DEVELOPMENT) && REG(0xE000ED10U) == scr);
    CHECK(Mcu_GetResetRawValue() == REG(0x58024530U));
    CHECK(Mcu_ApplyClock(MCU_CLOCK_HSI, 0U) == E_OK && SystemCoreClock == 64000000U);
    CHECK(Mcu_ApplyClock(MCU_CLOCK_PLL1_192MHZ, 0U) == E_NOT_OK);
    CHECK(Mcu_GetLastClockError() == MCU_CLOCK_PLL_LOCK_TIMEOUT && Mcu_GetFallbackResult() == MCU_CLOCK_OK);
    CHECK(Mcu_GetPllStatus() == MCU_PLL_UNLOCKED && Mcu_GetClockInfo().source == MCU_SOURCE_HSI);
    const uint32 cr = RCC_CR, cfgr = RCC_CFGR;
    CHECK(Mcu_DistributePllClock() == E_NOT_OK && Last(101U, 3U, 14U, DET_DEVELOPMENT));
    CHECK(RCC_CR == cr && RCC_CFGR == cfgr);
    CHECK(Mcu_InitClock(MCU_CLOCK_PLL1_192MHZ) == E_OK);
    CHECK(Mcu_GetClockInfo().source == MCU_SOURCE_HSI && (RCC_CR & (1U << 24U)) != 0U);
    for (uint32 i = 0U; i < MCU_PLL_POLL_LIMIT && Mcu_GetPllStatus() != MCU_PLL_LOCKED; ++i) {}
    CHECK(Mcu_GetPllStatus() == MCU_PLL_LOCKED && Mcu_DistributePllClock() == E_OK);
    Mcu_ClockInfoType clocks = Mcu_GetClockInfo();
    CHECK(clocks.source == MCU_SOURCE_PLL1 && SystemCoreClock == 192000000U);
    CHECK(clocks.ahbHz == 96000000U && clocks.apb1Hz == 48000000U && Mcu_GetTimerClockHz() == 96000000U);
    CHECK(Mcu_ApplyClock(MCU_CLOCK_HSI, 0U) == E_OK && Mcu_GetPllStatus() == MCU_PLL_UNLOCKED);
    CHECK(Mcu_GetClockInfo().ahbHz == 64000000U && Mcu_GetTimerClockHz() == 64000000U);
    CHECK(Mcu_ApplyClock(MCU_CLOCK_PLL1_600MHZ, MCU_PLL_POLL_LIMIT) == E_OK);
    CHECK(SystemCoreClock == 600000000U && Mcu_GetTimerClockHz() == 300000000U);
    CHECK(Delay_Init());
}

static void Case_Port(void)
{
    Port_RefreshPortDirection();
    CHECK(Last(124U, 2U, 15U, DET_DEVELOPMENT));
    Port_SetPinDirection(GPIO_PIN_PD10, PORT_PIN_IN);
    CHECK(Last(124U, 1U, 15U, DET_DEVELOPMENT));
    Port_Init(NULL);
    CHECK(Last(124U, 0U, 12U, DET_DEVELOPMENT));
    Port_Init(&Port_Config);
    Port_SetPinDirection(GPIO_PIN_PD10, PORT_PIN_IN);
    CHECK(Last(124U, 1U, 11U, DET_DEVELOPMENT));
    CHECK((GPIOD_MODER & (3U << 20U)) == (1U << 20U));
    Dio_WriteChannel(GPIO_PIN_PD10, STD_HIGH);
    GPIOD_MODER &= ~(3U << 20U);
    Port_RefreshPortDirection();
    CHECK((GPIOD_MODER & (3U << 20U)) == (1U << 20U) && (GPIOD_ODR & LD1_MASK) != 0U);
    const Port_PinConfigType pins[] = {
        {GPIO_PIN_PD10, PORT_PIN_OUT, PORT_PULL_DOWN, STD_LOW, TRUE},
        {GPIO_PIN_PD10, PORT_PIN_IN, PORT_PULL_NONE, STD_LOW, FALSE}
    };
    const Port_ConfigType duplicate = {pins, 2U};
    Port_Init(&duplicate);
    CHECK(Last(124U, 0U, 12U, DET_DEVELOPMENT) && (GPIOD_ODR & LD1_MASK) != 0U);
    const Port_ConfigType single = {pins, 1U};
    Port_Init(&single);
    CHECK((GPIOD_ODR & LD1_MASK) == 0U);
    Port_SetPinDirection(GPIO_PIN_PD13, PORT_PIN_IN);
    CHECK(Last(124U, 1U, 10U, DET_DEVELOPMENT));
}

static void Case_Dio(void)
{
    CHECK(Dio_ReadChannel(GPIO_PIN_PD13) == STD_LOW && Last(120U, 0U, 10U, DET_DEVELOPMENT));
    CHECK(Dio_ReadPort(GPIO_PORT_A) == 0U && Last(120U, 2U, 20U, DET_DEVELOPMENT));
    Dio_MaskedWritePort(UINT8_MAX, UINT16_MAX, UINT16_MAX);
    CHECK(Last(120U, 0x13U, 20U, DET_DEVELOPMENT));
    const Dio_ChannelGroupType forged = Dio_Ld1Group;
    Dio_WriteChannelGroup(&forged, STD_HIGH);
    CHECK(Last(120U, 5U, 31U, DET_DEVELOPMENT) && (GPIOD_ODR & LD1_MASK) == 0U);
    Port_SetPinDirection(GPIO_PIN_PD10, PORT_PIN_IN);
    Port_RefreshPortDirection();
    CHECK((GPIOD_MODER & (3U << 20U)) == 0U);
    Dio_WriteChannel(GPIO_PIN_PD10, STD_HIGH);
    CHECK(Delay_Us(50U) && Dio_ReadChannel(GPIO_PIN_PD10) == STD_LOW);
    CHECK((GPIOD_ODR & LD1_MASK) != 0U && Dio_FlipChannel(GPIO_PIN_PD10) == STD_LOW);
    CHECK(Dio_ReadChannel(GPIO_PIN_PD10) == STD_LOW);
    Dio_WritePort(GPIO_PORT_D, 0U);
    Dio_MaskedWritePort(GPIO_PORT_D, 0U, LD1_MASK);
    Dio_WriteChannelGroup(&Dio_Ld1Group, STD_LOW);
    CHECK((GPIOD_ODR & LD1_MASK) != 0U);
    Port_SetPinDirection(GPIO_PIN_PD10, PORT_PIN_OUT);
    CHECK(Delay_Us(10U) && Dio_ReadChannel(GPIO_PIN_PD10) == STD_HIGH);
    CHECK(Dio_FlipChannel(GPIO_PIN_PD10) == STD_LOW && (GPIOD_ODR & LD1_MASK) == 0U);
    Port_Init(&Port_Config);
}

static volatile uint32 callbacks;
static void Notify(void)
{
    ++callbacks;
    if (callbacks == 1U) {
        Gpt_StartTimer(1U, 200U);
    }
}

static void Case_Gpt(void)
{
    const Gpt_ConfigType config = {.channel = {
        {GPT_CH_MODE_CONTINUOUS, NULL}, {GPT_CH_MODE_ONESHOT, Notify}
    }};
    Gpt_DeInit();
    CHECK(Last(100U, 2U, 10U, DET_DEVELOPMENT));
    CHECK(Gpt_GetTimeElapsed(1U) == 0U && Last(100U, 3U, 10U, DET_DEVELOPMENT));
    CHECK(Gpt_GetTimeRemaining(1U) == 0U && Last(100U, 4U, 10U, DET_DEVELOPMENT));
    Gpt_Init(NULL);
    CHECK(Last(100U, 1U, 14U, DET_DEVELOPMENT));
    Gpt_Init(&config);
    Gpt_Init(&config);
    CHECK(Last(100U, 1U, 13U, DET_DEVELOPMENT));
    Gpt_EnableNotification(0U);
    CHECK(Last(100U, 7U, 20U, DET_DEVELOPMENT));
    Gpt_DisableNotification(0U);
    CHECK(Last(100U, 8U, 20U, DET_DEVELOPMENT));
    Gpt_StartTimer(1U, 0U);
    CHECK(Last(100U, 5U, 21U, DET_DEVELOPMENT));
    uint32 count = Det_GetCount();
    Gpt_StopTimer(0U);
    CHECK(Gpt_GetTimeElapsed(0U) == 0U && Gpt_GetTimeRemaining(0U) == 0U && Det_GetCount() == count);
    Gpt_StartTimer(1U, 200U);
    CHECK(Delay_Ms(1U) && callbacks == 0U);
    Gpt_StopTimer(1U);
    CHECK(Gpt_GetTimeElapsed(1U) == 200U && Gpt_GetTimeRemaining(1U) == 0U && Det_GetCount() == count);
    Gpt_EnableNotification(1U);
    Gpt_StartTimer(1U, 200U);
    CHECK(Delay_Ms(2U) && callbacks == 2U);
    Gpt_StartTimer(0U, 10000U);
    Gpt_StartTimer(0U, 20000U);
    CHECK(Last(100U, 5U, 11U, DET_RUNTIME));
    Gpt_DeInit();
    CHECK(Last(100U, 2U, 11U, DET_RUNTIME));
    CHECK(Delay_Us(500U));
    Gpt_StopTimer(0U);
    uint32 elapsed = Gpt_GetTimeElapsed(0U);
    CHECK(elapsed >= 490U && elapsed < 10000U && Gpt_GetTimeRemaining(0U) == 10000U - elapsed);
    count = Det_GetCount();
    Gpt_StopTimer(0U);
    CHECK(Delay_Us(50U) && Gpt_GetTimeElapsed(0U) == elapsed && Det_GetCount() == count);
    Gpt_DeInit();
    CHECK((RCC_APB1ENR1 & 9U) == 0U);
    RCC_APB1ENR1 |= 9U;
    (void)RCC_APB1ENR1;
    CHECK(REG(0x40000028U) == 0U && REG(0x40000C28U) == 0U);
    CHECK(REG(0x4000000CU) == 0U && REG(0x40000C0CU) == 0U);
    RCC_APB1ENR1 &= ~9U;
    Gpt_Init(&config);
    Gpt_StartTimer(1U, 200U);
    CHECK(Delay_Ms(1U) && callbacks == 2U);
    Gpt_DeInit();
}

void Test_Requirements(void)
{
    Case_Det();
    Case_Versions();
    Case_Clock();
    Case_Errors();
    Case_Port();
    Case_Dio();
    Case_Gpt();
    Det_Init(NULL);
    Det_Start();
}
