#include "requirements.h"
#include <errno.h>
#include "MemoryLayout.h"
#include "Eth.h"
#include "Cdd_I2c.h"
#include "Spi.h"
#include "SchM_Spi.h"
#include "Adc.h"
#include "Cdd_Lan8742.h"
#include "Can.h"
#include "Cdd_Nor.h"
#include "Cdd_Rtc.h"
#include "Crc.h"
#include "Delay.h"
#include "Det.h"
#include "Dio.h"
#include "Gpt.h"
#include "Icu.h"
#include "Mcu.h"
#include "Port.h"
#include "Pwm.h"
#include "Ocu.h"
#include "SchM.h"

volatile uint32 testStart;
volatile struct {
    uint32 checks, failure, ticks, alarms, edges, interval, highSamples, errors, tx, rx, i2c, groups, reference, temperature;
    uint32 spiSelect, spiRelease, spiOverrun, spiIrq, spiStress;
    uint32 ethTx, ethRx, frameLength, ethFaults, canFaults, adcFaults, hardwareUs;
    uint32 captureSum, mixedTicks, mixedEdges, mixedBuffers, mixedMatches;
    uint32 dutyHigh, dutyPeriod;
    uint32 ocuA, ocuB, ocuLatency;
    uint32 fifoLost, fifoRx;
    uint32 fdFrames, canChain, canReceived, ethChain, ethReceived;
    uint32 wakes, heapBytes;
    uint32 pwmRise, pwmFall, stamps, counts[3];
    uint32 probeAdc[6];
    uint32 rtcStatus, captureTicks, stackBytes, crcSwCycles, crcHwCycles;
    uint8 id[3];
    Cdd_Lan8742_Status phy;
} report;

__attribute__((noinline)) void Test_Done(void)
{
    __asm volatile ("" ::: "memory");
}

void Test_Require(bool passed, uint32 line)
{
    ++report.checks;
    if (!passed) {
        report.failure = line;
        Test_Done();
        for (;;) {}
    }
}
#define CHECK(expr) Test_Require((expr), __LINE__)

__attribute__((noinline)) static void Test_Rtc(void)
{
    Cdd_RtcTime time = {0};
    CHECK(Cdd_Rtc_Decode(0x235959U, 0x248229U, 127U, 255U, &time) == CDD_RTC_OK);
    CHECK(time.seconds == 1709251199U && time.milliseconds == 500U);
    CHECK(Cdd_Rtc_Decode(0x235959U, 0x238229U, 0U, 255U, &time) == CDD_RTC_INVALID);
    CHECK(Cdd_Rtc_Decode(0x00005AU, 0x248229U, 0U, 255U, &time) == CDD_RTC_INVALID);
    CHECK(Cdd_Rtc_Decode(0x000000U, 0x242229U, 0U, 255U, &time) == CDD_RTC_INVALID);
    CHECK(Cdd_Rtc_Decode(0x000000U, 0x248229U, 256U, 255U, &time) == CDD_RTC_INVALID);
    CHECK(time.seconds == 1709251199U && time.milliseconds == 500U);
    uint32 bdcr = *(volatile uint32 *)0x58024470U;
    report.rtcStatus = Cdd_Rtc_GetTime(&time);
    if ((bdcr & 0x8302U) != 0x8102U) { CHECK(report.rtcStatus == CDD_RTC_DISABLED); }
    CHECK(*(volatile uint32 *)0x58024470U == bdcr);
}

__attribute__((noinline)) static void Test_Crc(void)
{
    static const uint8 data[] = "123456789";
    CHECK(Crc_CalculateCRC8(data, 9U, 0U, TRUE) == 0x4BU);
    CHECK(Crc_CalculateCRC8H2F(data, 9U, 0U, TRUE) == 0xDFU);
    CHECK(Crc_CalculateCRC16(data, 9U, 0U, TRUE) == 0x29B1U);
    CHECK(Crc_CalculateCRC16ARC(data, 9U, 0U, TRUE) == 0xBB3DU);
    CHECK(Crc_CalculateCRC32(data, 9U, 0U, TRUE) == 0xCBF43926U);
    CHECK(Crc_CalculateCRC32P4(data, 9U, 0U, TRUE) == 0x1697D06AU);
    CHECK(Crc_CalculateCRC64(data, 9U, 0U, TRUE) == UINT64_C(0x995DC9BBDF1939FA));
    for (uint32 i = 0U; i <= 9U; ++i) {
        uint32 crc = Crc_CalculateCRC32(data, i, 0U, TRUE);
        CHECK(Crc_CalculateCRC32(data + i, 9U - i, crc, FALSE) == 0xCBF43926U);
    }
}

__attribute__((noinline)) static void Test_HardwareCrc(void)
{
    static uint8 bytes[513];
    for (uint32 i = 0U; i < sizeof bytes; ++i) { bytes[i] = (uint8)(i * 23U); }
    uint32 hw = 0U, part, start, end;
    CHECK(Crc_CalculateHardware32(CRC_IEEE, NULL, 1U, 0U, TRUE, &hw) == E_NOT_OK);
    volatile uint32 *gate = (volatile uint32 *)0x58024540U;
    CHECK((*gate & (1U << 19U)) == 0U);
    *gate |= 1U << 19U;
    CHECK(Crc_CalculateHardware32(CRC_IEEE, bytes, 1U, 0U, TRUE, &hw) == E_NOT_OK && hw == 0U);
    *gate &= ~(1U << 19U);
    for (uint32 p = 0U; p <= 1U; ++p) {
        CHECK(Delay_GetCycleCount(&start));
        uint32 sw = p == 0U ? Crc_CalculateCRC32(bytes + 1U, 512U, 0U, TRUE) :
                              Crc_CalculateCRC32P4(bytes + 1U, 512U, 0U, TRUE);
        CHECK(Delay_GetCycleCount(&end));
        report.crcSwCycles = end - start;
        CHECK(Delay_GetCycleCount(&start));
        Std_ReturnType rc = Crc_CalculateHardware32((Crc_PolynomialType)p, bytes + 1U, 512U, 0U, TRUE, &hw);
        CHECK(Delay_GetCycleCount(&end));
        report.crcHwCycles = end - start;
        CHECK(rc == E_OK && hw == sw);
        for (uint32 i = 0U; i <= 512U; ++i) {
            CHECK(Crc_CalculateHardware32((Crc_PolynomialType)p, bytes + 1U, i, 0U, TRUE, &part) == E_OK);
            CHECK(Crc_CalculateHardware32((Crc_PolynomialType)p, bytes + i + 1U, 512U - i, part, FALSE, &hw) == E_OK);
            CHECK(hw == sw);
        }
    }
    CHECK((*gate & (1U << 19U)) == 0U);
}

__attribute__((noinline)) static void Test_Diagnostics(void)
{
    Det_Event e;
    CHECK(Det_GetCount() == 0U);
    for (uint8 i = 0U; i < DET_CAPACITY + 3U; ++i) {
        (void)Det_ReportTransientFault(1U, 0U, 0U, i);
    }
    CHECK(Det_ReadRecent(DET_CAPACITY, &e) == E_NOT_OK);
    CHECK(Det_ReadRecent(DET_CAPACITY - 1U, &e) == E_OK && e.error == 3U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.kind == DET_TRANSIENT);
    Det_Init(NULL);
    Det_Start();
    Port_Init(&Port_Config);
    Dio_WriteChannel(DioConf_DioChannel_LD1, STD_HIGH);
    CHECK(Delay_Us(10U) && Dio_ReadChannelGroup(&Dio_Ld1Group) == STD_HIGH);
    Port_ConfigType bad = {NULL, 0U};
    Port_Init(&bad);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.module == PORT_MODULE_ID && e.error == 0x0CU);
    CHECK(Dio_FlipChannel(DioConf_DioChannel_LD1) == STD_LOW);
    Dio_WriteChannel(UINT16_MAX, STD_HIGH);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.module == DIO_MODULE_ID && e.api == 1U);
    CHECK(Dio_ReadChannelGroup(NULL) == 0U && Det_GetCount() == 3U);
}

static void Wake(void) { ++report.wakes; }

__attribute__((noinline)) static void Test_Sleep(void)
{
    const Gpt_ConfigType config = {.channel = {
        {GPT_CH_MODE_ONESHOT, Wake}, {GPT_CH_MODE_ONESHOT, NULL}
    }};
    volatile uint32 *scr = (volatile uint32 *)0xE000ED10U;
    uint32 original = *scr;
    Gpt_Init(&config);
    Gpt_EnableNotification(0U);
    for (uint32 i = 0U; i < 16U; ++i) {
        uint32 key = SchM_Enter();
        Mcu_SetMode(MCU_MODE_RUN);
        Gpt_StartTimer(0U, 1000U);
        Mcu_SetMode(MCU_MODE_SLEEP);
        uint32 preserved = SchM_Enter();
        uint32 isPending = *(volatile uint32 *)0xE000E204U & (1U << 19U);
        bool deferred = report.wakes == i;
        SchM_Exit(key);
        CHECK(preserved == 1U && isPending != 0U && deferred && *scr == original);
        CHECK(Delay_Us(20U) && report.wakes == i + 1U);
    }
    Gpt_DeInit();
}

extern void *_sbrk(ptrdiff_t incr);
extern uint8 _end;

__attribute__((noinline)) static void Test_Heap(void)
{
    uintptr_t start = (uintptr_t)&_end;
    CHECK(start == 0x20000200U && (uintptr_t)_sbrk(0) == start);
    report.heapBytes = BOARD_APP_STACK_START - start;
    ptrdiff_t span = (ptrdiff_t)report.heapBytes;
    errno = 0;
    CHECK(_sbrk(-1) == (void *)-1 && errno == ENOMEM);
    CHECK(_sbrk(PTRDIFF_MIN) == (void *)-1 && _sbrk(PTRDIFF_MAX) == (void *)-1);
    CHECK((uintptr_t)_sbrk(span) == start);
    CHECK(_sbrk(1) == (void *)-1 && _sbrk(-span - 1) == (void *)-1);
    CHECK((uintptr_t)_sbrk(-span) == BOARD_APP_STACK_START);
    CHECK((uintptr_t)_sbrk(0) == start);
    errno = 0;
}

static uint32 firstTick;
static void Tick(void)
{
    uint32 cycles;
    (void)Delay_GetCycleCount(&cycles);
    ++report.ticks;
    if (report.ticks == 1U) {
        firstTick = cycles;
    } else if (report.ticks == 11U) {
        report.interval = cycles - firstTick;
    }
}

static void Alarm(void) { ++report.alarms; }
static void Button(void) { ++report.edges; }

__attribute__((noinline)) static void Test_Timers(void)
{
    const Gpt_ConfigType cfg = { .channel = {
        {GPT_CH_MODE_CONTINUOUS, Tick}, {GPT_CH_MODE_ONESHOT, Alarm}
    }};
    Gpt_StartTimer(0U, 1000U);
    Gpt_Init(&cfg);
    Gpt_EnableNotification(0U);
    Gpt_EnableNotification(1U);
    Gpt_StartTimer(1U, 0U);
    Gpt_StartTimer(1U, 3000U);
    Gpt_StartTimer(0U, 1000U);
    Gpt_StartTimer(0U, 2000U);
    Det_Event e;
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.kind == DET_RUNTIME && e.api == 5U);
    CHECK(Delay_Ms(15U));
    Gpt_StopTimer(0U);
    CHECK(report.ticks >= 14U && report.ticks <= 16U && report.alarms == 1U);
    CHECK(report.interval > 5980000U && report.interval < 6020000U);
    CHECK(Gpt_GetTimeElapsed(1U) == 3000U && Gpt_GetTimeRemaining(1U) == 0U);
    CHECK(Gpt_GetTimeElapsed(0U) + Gpt_GetTimeRemaining(0U) == 1000U);
    Gpt_DisableNotification(1U);
    Gpt_StartTimer(1U, 200U);
    CHECK(Delay_Ms(1U) && report.alarms == 1U && Gpt_GetTimeElapsed(1U) == 200U);
    Gpt_DeInit();

    const Icu_ConfigType input = {.edge = ICU_FALLING_EDGE, .notification = Button};
    Icu_Init(&input);
    Icu_EnableEdgeDetection(0U);
    Icu_EnableNotification(0U);
    *(volatile uint32 *)0x58000008U = 1U << 13U;
    CHECK(Delay_Us(50U) && report.edges == 1U);
    CHECK(Icu_GetInputState(0U) == ICU_ACTIVE && Icu_GetInputState(0U) == ICU_IDLE);
    Icu_DisableNotification(0U);
    *(volatile uint32 *)0x58000008U = 1U << 13U;
    CHECK(Delay_Us(50U) && report.edges == 1U && Icu_GetInputState(0U) == ICU_ACTIVE);
    Icu_StartSignalMeasurement(IcuConf_IcuChannel_Hsi);
    CHECK(Delay_Us(100U) && Icu_GetInputState(1U) == ICU_ACTIVE);
    for (uint8 i = 0U; i < 16U; ++i) {
        CHECK(Delay_Us(60U));
        report.captureTicks = Icu_GetTimeElapsed(1U);
        CHECK(report.captureTicks >= 62U && report.captureTicks <= 66U);
    }
    Icu_StopSignalMeasurement(1U);
    CHECK(Icu_GetTimeElapsed(1U) == 0U && Icu_GetInputState(1U) == ICU_IDLE);
    Icu_DeInit();

    const Pwm_ConfigType pwm = {1000U, 0U, NULL};
    Pwm_Init(&pwm);
    CHECK(Delay_Ms(2U) && Pwm_GetOutputState(0U) == PWM_LOW);
    Pwm_SetDutyCycle(0U, PWM_FULL_DUTY);
    Dio_WriteChannel(DioConf_DioChannel_LD2, STD_LOW);
    CHECK(Delay_Ms(2U) && Pwm_GetOutputState(0U) == PWM_HIGH);
    Pwm_SetPeriodAndDuty(0U, 500U, 0x2000U);
    CHECK(Delay_Ms(2U));
    for (uint32 i = 0U; i < 500U; ++i) {
        report.highSamples += Pwm_GetOutputState(0U) == PWM_HIGH;
        if (!Delay_Us(11U)) {
            CHECK(false);
        }
    }
    CHECK(report.highSamples > 100U && report.highSamples < 150U);
    Pwm_SetOutputToIdle(0U);
    CHECK(Delay_Us(10U) && Pwm_GetOutputState(0U) == PWM_LOW);
    Pwm_DeInit();
    Port_Init(&Port_Config);
    report.errors = Det_GetCount();
    CHECK(report.errors == 7U);
}

static volatile uint32 stopAfter;
static void Stamp(void)
{
    ++report.stamps;
    if (report.stamps == stopAfter) { Icu_StopTimestamp(2U); }
}

__attribute__((noinline)) static void Test_Capture(void)
{
    Icu_ConfigType input = {.edge = ICU_FALLING_EDGE, .timestampNotification = Stamp};
    Icu_ValueType buffer[66] = {0U};
    Det_Event e;
    Icu_Init(&input);
    CHECK(Icu_GetTimestampIndex(2U) == 0U && Icu_GetEdgeNumbers(3U) == 0U);
    Icu_StartTimestamp(2U, NULL, 64U, 1U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 10U && e.api == 9U);
    Icu_StartTimestamp(2U, buffer, 0U, 1U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 14U);
    Icu_StartTimestamp(2U, buffer, 1U, 0U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 24U);
    Icu_StartTimestamp(3U, buffer, 1U, 1U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 11U);
    Icu_StopTimestamp(2U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 21U && e.kind == DET_RUNTIME);
    Icu_EnableNotification(2U);
    for (uint8 n = 0U; n < 24U; ++n) {
        Icu_SetActivationCondition(2U, (Icu_ActivationType)(n % 3U));
        Icu_StartTimestamp(2U, &buffer[1], 64U, 8U);
        CHECK(Delay_Us(1200U) && Icu_GetTimestampIndex(2U) == 64U);
        CHECK(buffer[0] == 0U && buffer[65] == 0U && report.stamps == 8U * (n + 1U));
        for (uint8 i = 2U; i <= 64U; ++i) {
            uint16 delta = (uint16)(buffer[i] - buffer[i - 1U]);
            uint16 expected = n % 3U == 2U ? 32U : 64U;
            CHECK(delta >= expected - 2U && delta <= expected + 2U);
        }
    }
    Icu_DisableNotification(2U);
    Icu_StartTimestamp(2U, buffer, 4U, 1U);
    CHECK(Delay_Us(100U) && report.stamps == 192U && Icu_GetTimestampIndex(2U) == 4U);
    uint32 key = SchM_Enter();
    Icu_StartTimestamp(2U, buffer, 8U, 1U);
    bool waited = Delay_Us(70U);
    SchM_Exit(key);
    CHECK(waited && Delay_Us(50U) && Icu_GetTimestampIndex(2U) == 0U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 0x82U && e.kind == DET_RUNTIME);
    Icu_DeInit();
    input.circularTimestamp = true;
    Icu_Init(&input);
    stopAfter = report.stamps + 5U;
    Icu_EnableNotification(2U);
    Icu_StartTimestamp(2U, buffer, 8U, 4U);
    CHECK(Delay_Us(500U) && report.stamps == stopAfter && Icu_GetTimestampIndex(2U) == 4U);
    uint16 wrapDelta = (uint16)(buffer[0] - buffer[7]);
    CHECK(wrapDelta >= 62U && wrapDelta <= 66U);
    for (uint8 edge = 0U; edge < 3U; ++edge) {
        Icu_ResetEdgeCount(3U);
        CHECK(Icu_GetEdgeNumbers(3U) == 0U);
        Icu_SetActivationCondition(3U, (Icu_ActivationType)edge);
        Icu_EnableEdgeCount(3U);
        Icu_StartSignalMeasurement(1U);
        CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 0x16U);
        Icu_StartTimestamp(2U, buffer, 8U, 4U);
        CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 0x16U && e.api == 9U);
        Icu_ResetEdgeCount(3U);
        CHECK(Delay_Ms(2U));
        Icu_DisableEdgeCount(3U);
        uint16 expected = edge == 2U ? 250U : 125U;
        uint16 value = Icu_GetEdgeNumbers(3U);
        report.counts[edge] = value;
        CHECK(value >= expected - 1U && value <= expected + 1U);
        CHECK(Delay_Us(100U) && Icu_GetEdgeNumbers(3U) == value);
        Icu_EnableEdgeCount(3U);
        CHECK(Delay_Ms(2U) && Icu_GetEdgeNumbers(3U) >= value + expected - 1U);
        Icu_DisableEdgeCount(3U);
    }
    Icu_DutyCycleType duty = {123U, 456U};
    Icu_GetDutyCycleValues(1U, &duty);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 11U && e.api == 17U);
    CHECK(duty.ActiveTime == 123U && duty.PeriodTime == 456U);
    Icu_GetDutyCycleValues(4U, NULL);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 10U && e.api == 17U);
    Icu_GetDutyCycleValues(4U, &duty);
    CHECK(duty.ActiveTime == 0U && duty.PeriodTime == 0U);
    Icu_StartSignalMeasurement(4U);
    for (uint32 i = 0U; i < 128U; ++i) {
        CHECK(Delay_Us(100U));
        key = SchM_Enter();
        Icu_GetDutyCycleValues(4U, &duty);
        report.dutyHigh = duty.ActiveTime;
        report.dutyPeriod = duty.PeriodTime;
        Icu_GetDutyCycleValues(4U, &duty);
        SchM_Exit(key);
        CHECK(report.dutyHigh >= 30U && report.dutyHigh <= 34U);
        CHECK(report.dutyPeriod >= 62U && report.dutyPeriod <= 66U);
        CHECK(duty.ActiveTime == 0U && duty.PeriodTime == 0U);
        CHECK(Icu_GetInputState(4U) == ICU_ACTIVE && Icu_GetInputState(1U) == ICU_IDLE);
    }
    Icu_StopSignalMeasurement(4U);
    Icu_GetDutyCycleValues(4U, &duty);
    CHECK(duty.ActiveTime == 0U && duty.PeriodTime == 0U);
    key = SchM_Enter();
    Icu_StartSignalMeasurement(4U);
    waited = Delay_Us(40U);
    SchM_Exit(key);
    CHECK(waited && Delay_Us(50U));
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 0x82U && e.api == 0x13U);
    Icu_StartTimestamp(2U, buffer, 8U, 4U);
    Icu_DeInit();
    CHECK(Delay_Us(200U) && report.stamps == stopAfter);
    CHECK((*(volatile uint32 *)0x58024548U & (1U << 6U)) == 0U);
}

static void PwmEvent(void)
{
    if (Pwm_GetOutputState(0U) == PWM_HIGH) { ++report.pwmRise; }
    else { ++report.pwmFall; }
    if (report.pwmRise + report.pwmFall == stopAfter) { Pwm_DisableNotification(0U); }
}

__attribute__((noinline)) static void Test_PwmNotifications(void)
{
    const Pwm_ConfigType pwm = {200U, 0U, PwmEvent};
    Det_Event e;
    stopAfter = 0U;
    Pwm_Init(&pwm);
    Pwm_EnableNotification(0U, PWM_BOTH_EDGES);
    CHECK(Delay_Ms(1U) && report.pwmRise == 0U && report.pwmFall == 0U);
    Pwm_SetDutyCycle(0U, PWM_FULL_DUTY);
    CHECK(Delay_Ms(2U) && report.pwmRise == 1U && report.pwmFall == 0U);
    Pwm_SetDutyCycle(0U, 0U);
    CHECK(Delay_Ms(2U) && report.pwmRise == 1U && report.pwmFall == 1U);
    Pwm_SetPeriodAndDuty(0U, 2U, 0x4000U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 3U && e.error == 0x80U);
    Pwm_SetDutyCycle(0U, 0x4000U);
    CHECK(Delay_Ms(20U));
    CHECK(report.pwmRise >= 100U && report.pwmRise <= 102U);
    CHECK(report.pwmFall >= 100U && report.pwmFall <= 102U);
    for (uint8 i = 0U; i < 20U; ++i) {
        Pwm_EnableNotification(0U, i % 2U == 0U ? PWM_RISING_EDGE : PWM_FALLING_EDGE);
        uint32 rise = report.pwmRise, fall = report.pwmFall;
        CHECK(Delay_Ms(2U));
        uint32 n = report.pwmRise - rise + report.pwmFall - fall;
        CHECK(n >= 9U && n <= 11U);
        CHECK(i % 2U == 0U ? report.pwmFall == fall : report.pwmRise == rise);
    }
    Pwm_DisableNotification(0U);
    uint32 count = report.pwmRise + report.pwmFall;
    CHECK(Delay_Ms(1U) && report.pwmRise + report.pwmFall == count);
    stopAfter = count + 7U;
    Pwm_EnableNotification(0U, PWM_BOTH_EDGES);
    CHECK(Delay_Ms(2U) && report.pwmRise + report.pwmFall == stopAfter);
    Pwm_EnableNotification(0U, PWM_BOTH_EDGES);
    Pwm_SetOutputToIdle(0U);
    CHECK(Delay_Ms(1U) && Pwm_GetOutputState(0U) == PWM_LOW);
    Pwm_SetPeriodAndDuty(0U, 100U, 0x4000U);
    CHECK(Delay_Ms(2U) && report.pwmRise + report.pwmFall >= stopAfter + 35U);
    Pwm_DeInit();
    CHECK((*(volatile uint32 *)0x58024548U & 4U) == 0U);
    Port_Init(&Port_Config);
}

static volatile uint16 expectedA;
static volatile bool late;
static void CompareA(void)
{
    uint16 latency = (uint16)(Ocu_GetCounter(0U) - expectedA);
    if (latency > report.ocuLatency) { report.ocuLatency = latency; }
    if (++report.ocuA == 512U) {
        Ocu_StopChannel(0U);
    } else {
        uint16 previous = expectedA;
        expectedA = (uint16)(expectedA + 500U);
        if (Ocu_SetAbsoluteThreshold(0U, previous, expectedA) != OCU_CM_IN_REF_INTERVAL) {
            late = true;
        }
    }
}

static void CompareB(void)
{
    ++report.ocuB;
    Ocu_StopChannel(1U);
}

__attribute__((noinline)) static void Test_Ocu(void)
{
    Ocu_ConfigType config = {.channels = {{0U, CompareA}, {0U, NULL}}};
    Det_Event e;
    CHECK(Ocu_GetCounter(0U) == 0U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 6U && e.error == 2U);
    CHECK(Ocu_StartChannel(0U) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 2U && e.error == 2U);
    Ocu_Init(&config);
    Ocu_Init(&config);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 0U && e.error == 7U);
    Ocu_EnableNotification(1U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 11U && e.error == 6U);
    Ocu_DisableNotification(1U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 10U && e.error == 6U);
    Ocu_SetPinState(0U, OCU_HIGH);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 4U && e.error == 10U);
    Ocu_SetPinAction(0U, OCU_TOGGLE);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 5U && e.error == 10U);
    CHECK(Ocu_StartChannel(2U) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 2U && e.error == 3U);
    CHECK(Ocu_StartChannel(0U) == E_OK && Ocu_StartChannel(0U) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.kind == DET_RUNTIME && e.api == 2U && e.error == 9U);
    Ocu_DeInit();
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.api == 1U && e.error == 4U);
    CHECK(Ocu_SetRelativeThreshold(0U, 200U) == OCU_CM_IN_REF_INTERVAL);
    CHECK(Delay_Us(300U) && report.ocuA == 0U);
    Ocu_StopChannel(0U);
    uint32 errors = Det_GetCount();
    Ocu_StopChannel(0U);
    CHECK(errors == Det_GetCount());
    uint16 ref = Ocu_GetCounter(0U);
    CHECK(Delay_Us(500U));
    uint16 elapsed = (uint16)(Ocu_GetCounter(1U) - ref);
    CHECK(elapsed >= 499U && elapsed <= 505U);
    CHECK(Ocu_SetAbsoluteThreshold(0U, ref, (uint16)(ref + 100U)) == OCU_CM_OUT_REF_INTERVAL);
    Ocu_DeInit();
    config.channels[1].notification = CompareB;
    Ocu_Init(&config);
    Ocu_EnableNotification(0U);
    Ocu_EnableNotification(1U);
    CHECK(Ocu_StartChannel(0U) == E_OK && Ocu_StartChannel(1U) == E_OK);
    ref = Ocu_GetCounter(0U);
    expectedA = (uint16)(ref + 500U);
    CHECK(Ocu_SetAbsoluteThreshold(0U, ref, expectedA) == OCU_CM_IN_REF_INTERVAL);
    CHECK(Ocu_SetRelativeThreshold(1U, 100U) == OCU_CM_IN_REF_INTERVAL);
    CHECK(Ocu_SetRelativeThreshold(1U, 1500U) == OCU_CM_IN_REF_INTERVAL);
    CHECK(Delay_Us(750U) && report.ocuA == 1U && report.ocuB == 0U);
    CHECK(Delay_Ms(2U) && report.ocuB == 1U);
    Ocu_DisableNotification(1U);
    CHECK(Ocu_SetRelativeThreshold(1U, 500U) == OCU_CM_IN_REF_INTERVAL);
    CHECK(Ocu_StartChannel(1U) == E_OK);
    CHECK(Delay_Ms(1U) && report.ocuB == 1U);
    Ocu_EnableNotification(1U);
    CHECK(Delay_Us(200U) && report.ocuB == 1U);
    CHECK(Ocu_SetRelativeThreshold(1U, 500U) == OCU_CM_IN_REF_INTERVAL);
    CHECK(Delay_Ms(260U) && report.ocuA == 512U && report.ocuB == 2U);
    CHECK(!late && report.ocuLatency < 15U);
    Ocu_DeInit();
    CHECK((*(volatile uint32 *)0x58024550U & (1U << 16U)) == 0U);
}

static void StressTick(void) { ++report.mixedTicks; }
static void StressCompare(void) { ++report.mixedMatches; }
static void StressPwm(void) { ++report.mixedEdges; }
static Icu_ValueType ring[32];
static volatile uint16 lastEnd;
static volatile bool discontinuity;
static void StressIcu(void)
{
    uint16 stamp = ring[31];
    uint16 span = (uint16)(stamp - lastEnd);
    if (report.mixedBuffers != 0U && (span < 1984U || span > 2112U)) { discontinuity = true; }
    lastEnd = stamp;
    report.captureSum += span;
    ++report.mixedBuffers;
}

__attribute__((noinline)) static void Test_IrqLoad(void)
{
    const Port_AlternatePinConfigType pins[] = {
        {GPIO_PIN_PA5, 5U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PA6, 5U, PORT_PULL_UP, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL}
    };
    const Spi_ConfigType spi = {.dividerCode = 5U, .fillByte = 0xFFU};
    CHECK(Port_ConfigureAlternate(pins, 2U));
    Spi_Init(&spi);
    CHECK(Spi_SetAsyncMode(SPI_INTERRUPT_MODE) == E_OK);
    CHECK(Spi_SetupEB(0U, NULL, NULL, UINT16_MAX) == E_OK);
    const Gpt_ConfigType gpt = {.channel = {
        {GPT_CH_MODE_CONTINUOUS, StressTick}, {GPT_CH_MODE_ONESHOT, NULL}
    }};
    const Ocu_ConfigType ocu = {.channels = {{5000U, StressCompare}, {0U, NULL}}};
    const Icu_ConfigType icu = {.edge = ICU_FALLING_EDGE, .timestampNotification = StressIcu,
                                .circularTimestamp = true};
    const Pwm_ConfigType pwm = {250U, 0x4000U, StressPwm};
    uint32 errors = Det_GetCount();
    Gpt_Init(&gpt);
    Ocu_Init(&ocu);
    Pwm_Init(&pwm);
    Icu_Init(&icu);
    Gpt_EnableNotification(0U);
    Icu_EnableNotification(2U);
    Ocu_EnableNotification(0U);
    Pwm_EnableNotification(0U, PWM_BOTH_EDGES);
    CHECK(Ocu_StartChannel(0U) == E_OK);
    Gpt_StartTimer(0U, 100U);
    Icu_StartTimestamp(2U, ring, 32U, 32U);
    uint32 start, end;
    CHECK(Delay_GetCycleCount(&start));
    for (uint32 k = 1U; k <= 4U; ++k) {
        CHECK(Spi_AsyncTransmit(0U) == E_OK);
        CHECK(Delay_Ms(1000U) && Delay_GetCycleCount(&end));
        CHECK(Spi_GetSequenceResult(0U) == SPI_SEQ_OK && Spi_GetStatus() == SPI_IDLE);
        report.spiStress += UINT16_MAX;
        CHECK(Det_GetCount() == errors);
        uint32 ticks = (end - start) / 60000U;
        uint32 edges = (end - start) / 75000U;
        /* HSI and the HSE PLL are independent. Compare accumulated capture
         * time against DWT, allowing one partial ring and startup latency. */
        uint32 timerTicks = (end - start) / 150U;
        CHECK(report.mixedTicks >= ticks - 1U && report.mixedTicks <= ticks + 2U);
        CHECK(report.mixedEdges >= edges - 1U && report.mixedEdges <= edges + 2U);
        CHECK(!discontinuity && report.captureSum >= timerTicks - 2200U &&
              report.captureSum <= timerTicks + 100U);
    }
    Icu_StopTimestamp(2U);
    Pwm_DisableNotification(0U);
    Gpt_StopTimer(0U);
    Ocu_StopChannel(0U);
    CHECK(report.mixedMatches == 61U);
    uint16 next = Icu_GetTimestampIndex(2U);
    for (uint16 i = 1U; i < 32U; ++i) {
        uint16 diff = (uint16)(ring[(next + i) % 32U] - ring[(next + i - 1U) % 32U]);
        CHECK(diff >= 62U && diff <= 66U);
    }
    Icu_DeInit();
    Pwm_DeInit();
    CHECK(Spi_DeInit() == E_OK);
    Ocu_DeInit();
    Gpt_DeInit();
    Port_Init(&Port_Config);
    CHECK(Det_GetCount() == errors);
}

static uint32 rxId;
static uint8 rxData[64];
static uint8 rxLength;

static void Tx(PduIdType handle) { report.tx = handle; }

static void Rx(Can_IdType id, const uint8 *data, uint8 length)
{
    rxId = id;
    rxLength = length;
    for (uint8 i = 0U; i < length; ++i) {
        rxData[i] = data[i];
    }
    ++report.rx;
}

__attribute__((noinline)) static void Test_Can(void)
{
    const Can_ConfigType cfg = {Tx, Rx, NULL, CAN_CLASSIC};
    uint8 bytes[] = {0x7FU, 0x00U, 0xFFU, 0x55U, 0xAAU, 0x20U, 0x01U, 0xE7U};
    Can_ControllerStateType mode;
    Can_Init(&cfg);
    Det_Event invalid;
    CHECK(Can_SetControllerMode(1U, CAN_CS_STARTED) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &invalid) == E_OK && invalid.module == 80U && invalid.api == 3U && invalid.error == 4U);
    CHECK(Can_GetControllerMode(0U, &mode) == E_OK && mode == CAN_CS_STOPPED);
    CHECK(Can_SetControllerMode(0U, CAN_CS_STARTED) == E_OK);
    Can_MainFunction_Mode();
    CHECK(Can_GetControllerMode(0U, &mode) == E_OK && mode == CAN_CS_STARTED);
    Can_PduType pdu = {0U, 8U, 0x123U, bytes};
    /* Hold INIT so the real Tx request remains pending. */
    *(volatile uint32 *)0x4000A018U |= 1U;
    CHECK(Delay_Us(50U) && Can_Write(0U, &pdu) == E_OK);
    CHECK((*(volatile uint32 *)0x4000A0C8U & 7U) != 0U);
    Can_MainFunction_Write();
    CHECK(Can_Write(0U, &pdu) == CAN_BUSY && Delay_Ms(12U));
    Can_MainFunction_Write();
    Det_Event event;
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.kind == DET_RUNTIME &&
          event.module == CAN_MODULE_ID && event.error == 0x84U);
    CHECK(Can_GetControllerMode(0U, &mode) == E_OK && mode == CAN_CS_STOPPED);
    ++report.canFaults;
    CHECK(Can_SetControllerMode(0U, CAN_CS_STARTED) == E_OK);
    Can_MainFunction_Mode();
    pdu.length = 9U;
    CHECK(Can_Write(0U, &pdu) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &invalid) == E_OK && invalid.api == 6U && invalid.error == 3U);
    for (uint8 n = 1U; n <= 18U; ++n) {
        pdu.id = (n & 1U) != 0U ? 0x123U : CAN_EXTENDED_ID | 0x1234567U;
        pdu.swPduHandle = n;
        pdu.length = n % 9U;
        bytes[0] = n;
        CHECK(Can_Write(0U, &pdu) == E_OK);
        CHECK(Can_Write(0U, &pdu) == CAN_BUSY);
        CHECK(Delay_Ms(1U));
        Can_MainFunction_Write();
        Can_MainFunction_Read();
        CHECK(report.tx == n && report.rx == n);
        CHECK(rxId == pdu.id && rxLength == pdu.length);
        for (uint8 i = 0U; i < pdu.length; ++i) {
            CHECK(bytes[i] == rxData[i]);
        }
    }
    CHECK(Can_SetControllerMode(0U, CAN_CS_STOPPED) == E_OK);
    Can_MainFunction_Mode();
    Can_DeInit();
}

static Adc_ValueGroupType *fromCallback;
static void Converted(void)
{
    ++report.groups;
    if (report.groups == 8U || report.groups == 12U) {
        CHECK(Adc_GetGroupStatus(0U) == ADC_STREAM_COMPLETED);
        CHECK(Adc_GetStreamLastPointer(0U, &fromCallback) == 1U);
    }
}

__attribute__((noinline)) static void Test_Stream(Adc_ValueGroupType *buffer, Adc_ValueGroupType *values)
{
    if (report.groups == 8U || report.groups == 12U) {
        CHECK(fromCallback == buffer && Adc_GetGroupStatus(0U) == ADC_IDLE);
        values[0] = fromCallback[0];
        values[1] = fromCallback[1];
        fromCallback = NULL;
    } else if ((report.groups % 2U) != 0U) {
        CHECK(Adc_ReadGroup(0U, values) == E_OK);
    } else {
        Adc_ValueGroupType *last;
        CHECK(Adc_GetStreamLastPointer(0U, &last) == 1U && last == buffer);
        values[0] = last[0];
        values[1] = last[1];
        CHECK(Adc_GetStreamLastPointer(0U, &last) == 0U && last == NULL);
    }
    CHECK(Adc_GetGroupStatus(0U) == ADC_IDLE);
}

__attribute__((noinline)) static void Test_Adc(void)
{
    Adc_ValueGroupType buffer[2], values[2];
    const Adc_ConfigType cfg = {Converted, 0U};
    Adc_Init(&cfg);
    Adc_ValueGroupType *last = buffer;
    Det_Event event;
    CHECK(Adc_GetStreamLastPointer(1U, &last) == 0U && last == NULL);
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.error == 0x15U && event.api == 11U);
    CHECK(Adc_GetStreamLastPointer(0U, NULL) == 0U);
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.error == 0x14U);
    CHECK(Adc_GetStreamLastPointer(0U, &last) == 0U && last == NULL);
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.kind == DET_RUNTIME && event.error == 12U);
    CHECK(Adc_GetGroupStatus(0U) == ADC_IDLE);
    CHECK(Adc_SetupResultBuffer(0U, buffer) == E_OK);
    Adc_EnableGroupNotification(0U);
    for (uint8 i = 0U; i < 8U; ++i) {
        Adc_StartGroupConversion(0U);
        CHECK(Adc_GetGroupStatus(0U) == ADC_BUSY);
        last = buffer;
        uint32 errors = Det_GetCount();
        CHECK(Adc_GetStreamLastPointer(0U, &last) == 0U && last == NULL && Det_GetCount() == errors);
        for (uint32 n = 0U; n < 100000U && Adc_GetGroupStatus(0U) == ADC_BUSY; ++n) {
            Adc_MainFunction();
        }
        Test_Stream(buffer, values);
        CHECK(report.groups == i + 1U);
        report.reference = values[0];
        report.temperature = values[1];
        CHECK(buffer[0] == values[0] && buffer[1] == values[1]);
        CHECK(values[0] > 1000U && values[0] < 3500U && values[1] > 0U && values[1] < 4095U);
    }
    Adc_StartGroupConversion(0U);
    Adc_StopGroupConversion(0U);
    CHECK(Adc_GetGroupStatus(0U) == ADC_IDLE);
    Adc_StopGroupConversion(0U);
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.api == 3U && event.error == 0x0CU);
    Adc_StartGroupConversion(0U);
    for (uint32 i = 0U; i < 100000U && Adc_GetGroupStatus(0U) == ADC_BUSY; ++i) {
        Adc_MainFunction();
    }
    CHECK(Adc_ReadGroup(0U, values) == E_OK && report.groups == 8U);
    Adc_EnableGroupNotification(0U);
    buffer[0] = 0xBBBBU;
    buffer[1] = 0xAAAAU;
    Adc_StartGroupConversion(0U);
    CHECK(Delay_Ms(2U));
    *(volatile uint32 *)0x40022000U = 12U; /* Consume EOC/EOS without passing a result. */
    Adc_MainFunction();
    Det_Event e;
    CHECK(Adc_GetGroupStatus(0U) == ADC_IDLE && Det_ReadRecent(0U, &e) == E_OK);
    CHECK(e.module == ADC_MODULE_ID && e.kind == DET_RUNTIME && e.error == 0x80U);
    CHECK(buffer[0] == 0xBBBBU && buffer[1] == 0xAAAAU && report.groups == 8U);
    ++report.adcFaults;
    Adc_DeInit();
    const Adc_ConfigType hw = {Converted, 1000U};
    Adc_Init(&hw);
    CHECK(Adc_SetupResultBuffer(0U, buffer) == E_OK);
    Adc_EnableGroupNotification(0U);
    Adc_EnableHardwareTrigger(0U);
    Adc_EnableHardwareTrigger(0U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.kind == DET_RUNTIME && e.api == 5U && e.error == 0x0BU);
    CHECK(Adc_GetGroupStatus(0U) == ADC_BUSY && Delay_Us(1100U));
    report.probeAdc[0] = *(volatile uint32 *)0x40022000U;
    Adc_MainFunction();
    CHECK(Adc_GetGroupStatus(0U) == ADC_BUSY && buffer[0] == 0xBBBBU);
    Adc_DisableHardwareTrigger(0U);
    CHECK(Delay_Ms(3U) && Adc_GetGroupStatus(0U) == ADC_IDLE && report.groups == 8U);
    CHECK((*(volatile uint32 *)0x40000400U & 1U) == 0U);
    Adc_DisableHardwareTrigger(0U);
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.api == 6U && event.error == 0x0CU);
    Adc_EnableHardwareTrigger(0U);
    for (uint32 i = 0U; i < 100000U && Adc_GetGroupStatus(0U) == ADC_BUSY; ++i) {
        Adc_MainFunction();
    }
    CHECK(Adc_ReadGroup(0U, values) == E_OK && report.groups == 8U);
    Adc_EnableGroupNotification(0U);
    buffer[0] = 0xBBBBU;
    buffer[1] = 0xAAAAU;
    Adc_EnableHardwareTrigger(0U);
    for (uint8 i = 1U; i <= 4U; ++i) {
        CHECK(Delay_Ms(1U));
        report.probeAdc[i] = *(volatile uint32 *)0x40022000U;
    }
    report.probeAdc[5] = *(volatile uint32 *)0x40000424U;
    Adc_MainFunction();
    CHECK(Adc_GetGroupStatus(0U) == ADC_IDLE && report.groups == 8U);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.module == ADC_MODULE_ID && e.error == 0x80U);
    CHECK(buffer[0] == 0xBBBBU && buffer[1] == 0xAAAAU);
    ++report.adcFaults;
    for (uint8 i = 0U; i < 4U; ++i) {
        uint32 start, end;
        CHECK(Delay_GetCycleCount(&start));
        Adc_EnableHardwareTrigger(0U);
        for (uint32 n = 0U; n < 100000U && Adc_GetGroupStatus(0U) == ADC_BUSY; ++n) {
            Adc_MainFunction();
        }
        CHECK(Delay_GetCycleCount(&end));
        report.hardwareUs = (end - start) / 600U;
        Test_Stream(buffer, values);
        CHECK(report.groups == 9U + i);
        CHECK(report.hardwareUs >= 2000U && report.hardwareUs <= 2200U);
        CHECK(values[0] > 1000U && values[0] < 3500U && values[1] > 0U && values[1] < 4095U);
    }
    Adc_DeInit();
    CHECK((*(volatile uint32 *)0x58024548U & 2U) == 0U);
}

__attribute__((noinline)) static void Test_Serial(void)
{
    /* Use the SCK pad for clock feedback. No slave select is asserted. */
    const Port_AlternatePinConfigType spi[] = {
        {GPIO_PIN_PA5, 5U, PORT_PULL_NONE, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PA6, 5U, PORT_PULL_UP, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL}
    };
    CHECK(Port_ConfigureAlternate(spi, 2U));
    uint8 data[33] = {0U};
    const Spi_ConfigType config = {.mode = 0U, .dividerCode = 5U, .fillByte = 0xFFU};
    Spi_Init(&config);
    CHECK(Spi_GetStatus() == SPI_IDLE);
    CHECK(Spi_SetupEB(0U, data, data, 0U) == E_NOT_OK);
    CHECK(Spi_SetupEB(0U, data, data, sizeof data) == E_OK);
    CHECK(Spi_SyncTransmit(0U) == E_OK && Spi_GetJobResult(0U) == SPI_JOB_OK);
    for (uint8 i = 0U; i < sizeof data; ++i) {
        CHECK(data[i] == 0xFFU);
    }
    CHECK(Spi_SetupEB(0U, NULL, NULL, 1U) == E_OK);
    CHECK(Spi_SyncTransmit(0U) == E_OK && Spi_GetSequenceResult(0U) == SPI_SEQ_OK);
    CHECK(Spi_DeInit() == E_OK);
    uint32 mux = *(volatile uint32 *)0x58024450U;
    CHECK(Cdd_I2c_Init() == CDD_I2C_OK);
    CHECK(Cdd_I2c_Init() == CDD_I2C_BUSY);
    const Port_AlternatePinConfigType alt = {GPIO_PIN_PB8, 4U, PORT_PULL_UP, PORT_SPEED_LOW, PORT_OUTPUT_OPEN_DRAIN};
    CHECK(!Port_ConfigureAlternate(&alt, 1U));
    CHECK(Cdd_I2c_Transfer(0x7FU, NULL, 0U, NULL, 0U) == CDD_I2C_INVALID);
    CHECK(Delay_Ms(1U));
    report.i2c = Cdd_I2c_Transfer(0x76U, NULL, 0U, NULL, 0U);
    CHECK(report.i2c == CDD_I2C_NACK || report.i2c == CDD_I2C_OK);
    CHECK(Cdd_I2c_Transfer(0x76U, NULL, 0U, NULL, 0U) == report.i2c);
    Cdd_I2c_DeInit();
    CHECK(mux == *(volatile uint32 *)0x58024450U && Port_ConfigureAlternate(&alt, 1U));
}

/* Only PA5/PA6 from Test_Serial are connected to the SPI peripheral.
 * The select hook records calls without driving an external slave. */
static volatile uint32 spiEvents;
static volatile bool spiSelected, spiReset, cancelLinked;

static void SpiTrace(uint8 event)
{
    uint32 context;
    __asm volatile ("mrs %0, ipsr" : "=r"(context));
    if (context != 0U) {
        CHECK(context == 16U + 58U);
        ++report.spiIrq;
    }
    spiEvents = (spiEvents << 4U) | event;
}

static void SpiSelect(boolean selected)
{
    CHECK(spiSelected != (selected != FALSE));
    spiSelected = selected != FALSE;
    CHECK(Spi_GetHWUnitStatus(0U) == SPI_BUSY);
    if (selected != FALSE) {
        ++report.spiSelect;
        if (spiReset) {
            /* Simulate loss of the programmed peripheral while selected. */
            volatile uint32 *rst = (volatile uint32 *)0x58024498U;
            *rst |= 1U << 12U;
            (void)*rst;
            *rst &= ~(1U << 12U);
        }
    } else {
        ++report.spiRelease;
    }
}

static void SpiJobEb(void)
{
    CHECK(!spiSelected && Spi_GetHWUnitStatus(0U) == SPI_IDLE);
    SpiTrace(Spi_GetJobResult(0U) == SPI_JOB_OK ? 1U : 9U);
    if (cancelLinked) { Spi_Cancel(2U); }
}

static void SpiJobIb(void)
{
    uint8 copy[SPI_IB_SIZE];
    CHECK(!spiSelected && Spi_GetJobResult(1U) == SPI_JOB_OK && Spi_ReadIB(1U, copy) == E_OK);
    CHECK(copy[0] == 0xFFU);
    SpiTrace(2U);
}

static void SpiSeqEb(void) { SpiTrace(Spi_GetSequenceResult(0U) == SPI_SEQ_OK ? 3U : 8U); }
static void SpiSeqIb(void) { SpiTrace(Spi_GetSequenceResult(1U) == SPI_SEQ_OK ? 4U : 7U); }
static void SpiSeqBoth(void) { SpiTrace(Spi_GetSequenceResult(2U) == SPI_SEQ_OK ? 5U : 6U); }

static void SpiDrain(uint32 expected)
{
    for (uint32 i = 0U; i < 100000U && Spi_GetStatus() != SPI_IDLE; ++i) {
        Spi_MainFunction_Handling();
    }
    CHECK(Spi_GetStatus() == SPI_IDLE && spiEvents == expected);
    CHECK(!spiSelected && report.spiSelect == report.spiRelease);
    spiEvents = 0U;
}

static void SpiLastError(uint8 api, uint8 code, Det_Kind kind)
{
    Det_Event event;
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.module == SPI_MODULE_ID &&
          event.instance == 0U && event.api == api && event.error == code && event.kind == kind);
}

__attribute__((noinline)) static void Test_SpiAsync(void)
{
    static uint8 data[259];
    static const Spi_ConfigType config = {
        .dividerCode = 5U, .fillByte = 0xA5U, .select = SpiSelect,
        .jobEnd = {SpiJobEb, SpiJobIb}, .sequenceEnd = {SpiSeqEb, SpiSeqIb, SpiSeqBoth}
    };
    CHECK(Spi_AsyncTransmit(0U) == E_NOT_OK);
    SpiLastError(3U, 0x1AU, DET_DEVELOPMENT);
    uint32 mux = *(volatile uint32 *)0x58024454U;
    Spi_Init(&config);
    const Port_AlternatePinConfigType alt = {GPIO_PIN_PA6, 5U, PORT_PULL_UP, PORT_SPEED_HIGH, PORT_OUTPUT_PUSH_PULL};
    CHECK(!Port_ConfigureAlternate(&alt, 1U));
    CHECK(Spi_GetStatus() == SPI_IDLE && Spi_GetJobResult(1U) == SPI_JOB_OK &&
          Spi_GetSequenceResult(2U) == SPI_SEQ_OK && Spi_GetHWUnitStatus(0U) == SPI_IDLE);
    Spi_Init(&config);
    SpiLastError(0U, 0x4AU, DET_DEVELOPMENT);
    CHECK(Spi_GetJobResult(2U) == SPI_JOB_FAILED);
    SpiLastError(7U, 0x0BU, DET_DEVELOPMENT);
    CHECK(Spi_GetHWUnitStatus(1U) == SPI_UNINIT);
    SpiLastError(0x0BU, 0x0EU, DET_DEVELOPMENT);
    CHECK(Spi_AsyncTransmit(3U) == E_NOT_OK);
    SpiLastError(3U, 0x0CU, DET_DEVELOPMENT);
    CHECK(Spi_WriteIB(0U, data) == E_NOT_OK && Spi_SetupEB(1U, data, data, 1U) == E_NOT_OK);
    SpiLastError(5U, 0x0AU, DET_DEVELOPMENT);
    CHECK(Spi_SetupEB(0U, NULL, NULL, 0U) == E_NOT_OK);
    SpiLastError(5U, 0x0DU, DET_DEVELOPMENT);
    CHECK(Spi_ReadIB(1U, NULL) == E_NOT_OK);
    SpiLastError(4U, 0x10U, DET_DEVELOPMENT);
    CHECK(Spi_ReadIB(1U, data) == E_NOT_OK && Spi_AsyncTransmit(2U) == E_NOT_OK);
    CHECK(Spi_SetupEB(0U, NULL, data, sizeof data) == E_OK && Spi_WriteIB(1U, data) == E_OK);
    CHECK(Spi_AsyncTransmit(1U) == E_OK && Spi_AsyncTransmit(0U) == E_OK);
    CHECK(Spi_GetJobResult(1U) == SPI_JOB_QUEUED && Spi_GetSequenceResult(0U) == SPI_SEQ_PENDING);
    CHECK(Spi_AsyncTransmit(1U) == E_NOT_OK);
    SpiLastError(3U, 0x2AU, DET_RUNTIME);
    CHECK(Spi_AsyncTransmit(2U) == E_NOT_OK);
    SpiLastError(3U, 0x2AU, DET_RUNTIME);
    CHECK(Spi_SyncTransmit(0U) == E_NOT_OK);
    SpiLastError(10U, 0x3AU, DET_RUNTIME);
    CHECK(Spi_SetAsyncMode(SPI_INTERRUPT_MODE) == E_NOT_OK && Spi_DeInit() == E_NOT_OK);
    CHECK(Spi_WriteIB(1U, NULL) == E_NOT_OK && Spi_SetupEB(0U, NULL, NULL, 1U) == E_NOT_OK);
    CHECK(Spi_ReadIB(1U, data) == E_NOT_OK && report.spiSelect == 0U);
    Spi_MainFunction_Handling();
    CHECK(Spi_GetJobResult(0U) == SPI_JOB_PENDING && Spi_GetHWUnitStatus(0U) == SPI_BUSY);
    SpiDrain(0x1324U);
    for (uint16 i = 0U; i < sizeof data; ++i) { CHECK(data[i] == 0xFFU); }
    uint8 copy[SPI_IB_SIZE + 1U] = {0U};
    CHECK(Spi_ReadIB(1U, copy) == E_OK && copy[SPI_IB_SIZE] == 0U);
    for (uint8 i = 0U; i < SPI_IB_SIZE; ++i) { CHECK(copy[i] == 0xFFU); }
    CHECK(Spi_WriteIB(1U, NULL) == E_OK && Spi_AsyncTransmit(2U) == E_OK);
    SpiDrain(0x125U);
    CHECK(Spi_AsyncTransmit(1U) == E_OK);
    Spi_Cancel(1U);
    SpiDrain(7U);
    CHECK(Spi_GetJobResult(1U) == SPI_JOB_OK && Spi_GetSequenceResult(1U) == SPI_SEQ_CANCELED);
    CHECK(Spi_AsyncTransmit(2U) == E_OK);
    Spi_MainFunction_Handling();
    Spi_Cancel(2U);
    CHECK(Spi_GetSequenceResult(2U) == SPI_SEQ_PENDING && spiSelected);
    SpiDrain(0x16U);
    CHECK(Spi_GetSequenceResult(2U) == SPI_SEQ_CANCELED && Spi_GetJobResult(1U) == SPI_JOB_OK);

    /* Let a service deadline expire with RX data pending. */
    CHECK(Spi_AsyncTransmit(2U) == E_OK);
    Spi_MainFunction_Handling();
    CHECK(Delay_Ms(12U));
    SpiDrain(0x96U);
    SpiLastError(3U, 0x80U, DET_RUNTIME);
    CHECK(Spi_GetSequenceResult(2U) == SPI_SEQ_FAILED && Spi_GetJobResult(0U) == SPI_JOB_FAILED);
    CHECK(Spi_GetJobResult(1U) == SPI_JOB_OK);

    /* Deliberately bypass the four-frame bound to exercise the silicon OVR flag. */
    CHECK(Spi_AsyncTransmit(0U) == E_OK && Spi_AsyncTransmit(1U) == E_OK);
    Spi_MainFunction_Handling();
    volatile uint32 *sr = (volatile uint32 *)0x42003014U;
    for (uint32 i = 0U; i < 48U && (*sr & 64U) == 0U; ++i) {
        if ((*sr & 2U) != 0U) { *(volatile uint8 *)0x42003020U = 0xA5U; }
        CHECK(Delay_Us(12U));
    }
    report.spiOverrun = *sr;
    CHECK((report.spiOverrun & 64U) != 0U);
    SpiDrain(0x9824U);
    CHECK(Spi_GetJobResult(0U) == SPI_JOB_FAILED && Spi_GetSequenceResult(0U) == SPI_SEQ_FAILED);
    SpiLastError(3U, 0x80U, DET_RUNTIME);

    spiReset = true;
    CHECK(Spi_SyncTransmit(2U) == E_NOT_OK && Spi_GetJobResult(0U) == SPI_JOB_FAILED);
    spiReset = false;
    SpiLastError(10U, 0x80U, DET_RUNTIME);
    CHECK(!spiSelected && Spi_SyncTransmit(2U) == E_OK && report.spiIrq == 0U && spiEvents == 0U);
    CHECK(Spi_SetAsyncMode(SPI_INTERRUPT_MODE) == E_OK);
    uint32 key = SchM_Enter();
    CHECK(Spi_AsyncTransmit(1U) == E_OK && Spi_AsyncTransmit(0U) == E_OK);
    CHECK(Spi_GetStatus() == SPI_BUSY && Spi_SetAsyncMode(SPI_POLLING_MODE) == E_NOT_OK);
    SchM_Exit(key);
    CHECK(Delay_Ms(5U) && Spi_GetStatus() == SPI_IDLE && report.spiIrq == 4U);
    SpiDrain(0x1324U);
    cancelLinked = true;
    CHECK(Spi_AsyncTransmit(2U) == E_OK && Delay_Ms(5U));
    SpiDrain(0x16U);
    cancelLinked = false;
    CHECK(Spi_SetupEB(0U, NULL, NULL, 1U) == E_OK && Spi_AsyncTransmit(2U) == E_OK);
    CHECK(Delay_Ms(1U) && Spi_GetStatus() == SPI_IDLE && report.spiIrq == 9U);
    SpiDrain(0x125U);
    /* IRQ loss with no RX to wake the CPU. The periodic call only pends IRQ58. */
    spiReset = true;
    CHECK(Spi_AsyncTransmit(0U) == E_OK && Delay_Ms(12U) && spiSelected);
    spiReset = false;
    Spi_MainFunction_Handling();
    CHECK(Delay_Us(50U) && Spi_GetSequenceResult(0U) == SPI_SEQ_FAILED && report.spiIrq == 11U);
    SpiDrain(0x98U);
    CHECK(Spi_SetAsyncMode(SPI_POLLING_MODE) == E_OK && Spi_AsyncTransmit(0U) == E_OK);
    CHECK(Delay_Us(100U) && Spi_GetJobResult(0U) == SPI_JOB_QUEUED);
    SpiDrain(0x13U);
    CHECK(Spi_DeInit() == E_OK && Spi_GetStatus() == SPI_UNINIT);
    CHECK(mux == *(volatile uint32 *)0x58024454U && Port_ConfigureAlternate(&alt, 1U));
}

static const uint8 local[6] = {2U, 0U, 0U, 0U, 0U, 1U};
static uint16 expectedLength;
static void EthernetTx(Eth_BufIdxType index, Std_ReturnType rc)
{
    if (rc == E_NOT_OK) {
        ++report.ethFaults;
        return;
    }
    CHECK(rc == E_OK && index == report.ethTx % 4U);
    ++report.ethTx;
}
static void EthernetRx(uint16 type, const uint8 *source, const uint8 *data, uint16 size)
{
    Eth_RxStatusType nested;
    Eth_Receive(0U, 0U, &nested);
    CHECK(nested == ETH_NOT_RECEIVED && Eth_SetControllerMode(0U, ETH_MODE_DOWN) == E_NOT_OK);
    report.frameLength = size;
    CHECK(type == 0x88B5U && size == expectedLength);
    for (uint8 i = 0U; i < 6U; ++i) {
        CHECK(source[i] == local[i]);
    }
    bool equal = true;
    for (uint16 i = 0U; i < size; ++i) {
        equal = equal && data[i] == (uint8)(i + report.ethRx);
    }
    CHECK(equal);
    ++report.ethRx;
}

__attribute__((noinline)) static void Test_Eth(void)
{
    const Eth_ConfigType cfg = {{2U, 0U, 0U, 0U, 0U, 1U}, EthernetTx, EthernetRx};
    Eth_Init(&cfg);
    Det_Event bad;
    Eth_ModeType unused;
    CHECK(Eth_GetControllerMode(1U, &unused) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &bad) == E_OK && bad.module == 88U && bad.api == 4U && bad.error == 1U);
    CHECK(Eth_GetControllerMode(0U, NULL) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &bad) == E_OK && bad.module == 88U && bad.api == 4U && bad.error == 3U);
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_ACTIVE) == E_OK);
    /* Stall TX DMA without using an invalid descriptor address. */
    *(volatile uint32 *)0x40029104U &= ~1U;
    Eth_BufIdxType blocked;
    uint8 *data;
    uint16 size = 46U;
    CHECK(Eth_ProvideTxBuffer(0U, 0U, &blocked, &data, &size) == BUFREQ_OK);
    CHECK(Eth_Transmit(0U, blocked, 0x88B5U, TRUE, size, local) == E_OK);
    CHECK(Delay_Ms(12U));
    Eth_TxConfirmation(0U);
    Eth_ModeType mode;
    CHECK(report.ethFaults == 1U && Eth_GetControllerMode(0U, &mode) == E_OK && mode == ETH_MODE_DOWN);
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_ACTIVE) == E_OK);
    for (uint8 n = 0U; n < 12U; ++n) {
        Eth_BufIdxType index;
        uint8 *payload;
        uint16 length = n < 4U || n % 2U == 0U ? 46U : 1500U;
        expectedLength = length;
        CHECK(Eth_ProvideTxBuffer(0U, 0U, &index, &payload, &length) == BUFREQ_OK);
        CHECK(Eth_ProvideTxBuffer(0U, 0U, &index, &payload, &length) == BUFREQ_E_BUSY);
        for (uint16 i = 0U; i < length; ++i) {
            payload[i] = (uint8)(i + n);
        }
        CHECK(Eth_Transmit(0U, index, 0x88B5U, TRUE, length, local) == E_OK);
        CHECK(Delay_Ms(2U));
        Eth_TxConfirmation(0U);
        CHECK(report.ethTx == n + 1U);
        /* Fill all four RX descriptors before returning any on the first pass. */
        if (n >= 3U) {
            while (report.ethRx <= n) {
                Eth_RxStatusType result;
                Eth_Receive(0U, 0U, &result);
                CHECK(result == (report.ethRx <= n ? ETH_RECEIVED_MORE_DATA_AVAILABLE : ETH_RECEIVED));
            }
        }
    }
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_DOWN) == E_OK);
}

__attribute__((noinline)) static void Test_CanFd(void)
{
    static const uint8 sizes[] = {8U,12U,16U,20U,24U,32U,48U,64U};
    Can_ErrorStateType state;
    uint8 tx, rx;
    static uint8 payload[64];
    Det_Event e;
    CHECK(Can_GetControllerErrorState(0U, &state) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 5U && e.api == 0x11U);
    CHECK(Can_GetControllerTxErrorCounter(0U, &tx) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 5U && e.api == 0x31U);
    CHECK(Can_GetControllerRxErrorCounter(0U, &rx) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 5U && e.api == 0x30U);
    for (uint8 brs = 0U; brs < 2U; ++brs) {
        const Can_ConfigType config = {Tx, Rx, NULL, brs ? CAN_FD_BRS : CAN_FD};
        Can_Init(&config);
        CHECK(Can_SetControllerMode(0U, CAN_CS_STARTED) == E_OK);
        Can_MainFunction_Mode();
        CHECK(Can_GetControllerErrorState(1U, &state) == E_NOT_OK);
        CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 4U && e.api == 0x11U);
        CHECK(Can_GetControllerErrorState(0U, NULL) == E_NOT_OK);
        CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 1U && e.api == 0x11U);
        CHECK(Can_GetControllerTxErrorCounter(1U, &tx) == E_NOT_OK);
        CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 4U && e.api == 0x31U);
        CHECK(Can_GetControllerTxErrorCounter(0U, NULL) == E_NOT_OK);
        CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 1U && e.api == 0x31U);
        CHECK(Can_GetControllerRxErrorCounter(1U, &rx) == E_NOT_OK);
        CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 4U && e.api == 0x30U);
        CHECK(Can_GetControllerRxErrorCounter(0U, NULL) == E_NOT_OK);
        CHECK(Det_ReadRecent(0U, &e) == E_OK && e.error == 1U && e.api == 0x30U);
        Can_PduType pdu = {0U, 65U, CAN_FD_ID | 0x321U, payload};
        CHECK(Can_Write(0U, &pdu) == E_NOT_OK);
        pdu.id = 0x321U;
        pdu.length = 9U;
        CHECK(Can_Write(0U, &pdu) == E_NOT_OK);
        for (uint8 n = 0U; n <= 65U; ++n) {
            pdu.length = n == 65U ? 8U : n;
            pdu.swPduHandle = 19U + report.fdFrames;
            pdu.id = n == 65U ? 0x7FFU : CAN_FD_ID | ((n & 1U) ? 0x321U : CAN_EXTENDED_ID | 0x1FFFFFFFU);
            for (uint8 i = 0U; i < pdu.length; ++i) { payload[i] = n + i; }
            CHECK(Can_Write(0U, &pdu) == E_OK);
            CHECK(Delay_Ms(2U));
            Can_MainFunction_Write();
            uint32 fifo = *(volatile uint32 *)0x4000A090U;
            CHECK((fifo & 15U) == 1U);
            uint32 control = ((volatile uint32 *)0x4000AC00U)[45U + 18U * ((fifo >> 8U) & 3U)];
            CHECK(((control >> 20U) & 3U) == (n == 65U ? 0U : 2U + brs));
            Can_MainFunction_Read();
            ++report.fdFrames;
            CHECK(report.rx == 18U + report.fdFrames && report.tx == pdu.swPduHandle && rxId == pdu.id);
            uint8 wire = pdu.length;
            if (wire > 8U) {
                uint8 index = 0U;
                while (wire > sizes[index]) { ++index; }
                wire = sizes[index];
            }
            CHECK(rxLength == wire);
            for (uint8 i = 0U; i < wire; ++i) {
                CHECK(rxData[i] == (i < pdu.length ? payload[i] : 0xCCU));
            }
        }
        CHECK(Can_GetControllerErrorState(0U, &state) == E_OK && state == CAN_ERRORSTATE_ACTIVE);
        CHECK(Can_GetControllerRxErrorCounter(0U, &rx) == E_OK && rx == 0U);
        CHECK(Can_GetControllerTxErrorCounter(0U, &tx) == E_OK && tx == 0U);
        CHECK(Can_SetControllerMode(0U, CAN_CS_STOPPED) == E_OK);
        Can_MainFunction_Mode();
        Can_DeInit();
    }
}

static void CanFifoRx(Can_IdType id, const uint8 *data, uint8 length)
{
    uint8 sequence = report.fifoRx % 4U;
    uint8 expected = (uint8)((report.fifoRx / 4U) * 5U + (sequence == 3U ? 4U : sequence));
    CHECK(id == 0x412U && length == 1U && data[0] == expected);
    ++report.fifoRx;
}

__attribute__((noinline)) static void Test_CanFifo(void)
{
    const Can_ConfigType cfg = {.rxIndication = CanFifoRx};
    volatile uint32 *ir = (volatile uint32 *)0x4000A050U;
    volatile uint32 *fifo = (volatile uint32 *)0x4000A090U;
    uint8 data = 0U;
    Can_PduType frame = {1U, 1U, 0x412U, &data};
    Can_Init(&cfg);
    CHECK(Can_SetControllerMode(0U, CAN_CS_STARTED) == E_OK);
    Can_MainFunction_Mode();
    for (uint8 cycle = 0U; cycle < 16U; ++cycle) {
        uint32 errors = Det_GetCount();
        for (uint8 i = 0U; i < 4U; ++i) {
            CHECK(Can_Write(0U, &frame) == E_OK && Delay_Ms(1U));
            ++data;
            Can_MainFunction_Write();
            if (i == 2U) { CHECK((*fifo & 0x0100000FU) == 0x01000003U && (*ir & 4U) == 0U); }
        }
        CHECK((*fifo & 15U) == 3U && (*ir & 4U) != 0U);
        Can_MainFunction_Read();
        Det_Event e;
        CHECK(Det_ReadRecent(0U, &e) == E_OK && e.module == CAN_MODULE_ID &&
              e.kind == DET_RUNTIME && e.api == 8U && e.error == 1U);
        CHECK((*fifo & 15U) == 0U && (*ir & 4U) == 0U);
        Can_MainFunction_Read();
        CHECK(Det_GetCount() == errors + 1U);
        ++report.fifoLost;
        CHECK(Can_Write(0U, &frame) == E_OK && Delay_Ms(1U));
        ++data;
        Can_MainFunction_Write();
        Can_MainFunction_Read();
        CHECK(report.fifoRx == 4U * (cycle + 1U) && Det_GetCount() == errors + 1U);
    }
    CHECK(Can_SetControllerMode(0U, CAN_CS_STOPPED) == E_OK);
    Can_MainFunction_Mode();
    Can_DeInit();
}

static void ChainCan(uint8 n)
{
    uint8 data[1] = {n};
    Can_PduType frame = {n, 1U, 0x531U, data};
    CHECK(Can_Write(0U, &frame) == E_OK);
    CHECK(Can_Write(0U, &frame) == CAN_BUSY);
}

static void ChainMode(Can_ControllerStateType mode)
{
    CHECK(Can_SetControllerMode(0U, mode == CAN_CS_STARTED ? CAN_CS_STOPPED : CAN_CS_STARTED) == E_NOT_OK);
    if (mode == CAN_CS_STARTED) { ChainCan(1U); }
}

static void ChainTx(PduIdType handle)
{
    CHECK(handle == ++report.canChain);
    CHECK(Can_SetControllerMode(0U, CAN_CS_STOPPED) == E_NOT_OK);
    Can_MainFunction_Read();
    CHECK(report.canReceived < handle);
    if ((handle & 1U) != 0U) { ChainCan((uint8)(handle + 1U)); }
}

static void ChainRx(Can_IdType id, const uint8 *data, uint8 length)
{
    CHECK(id == 0x531U && length == 1U && data[0] == ++report.canReceived);
    CHECK(Can_SetControllerMode(0U, CAN_CS_STOPPED) == E_NOT_OK);
    Can_MainFunction_Read();
    CHECK(report.canReceived == data[0]);
    if ((data[0] & 1U) == 0U && data[0] != 32U) { ChainCan(data[0] + 1U); }
}

__attribute__((noinline)) static void Test_CanCallbacks(void)
{
    const Can_ConfigType config = {ChainTx, ChainRx, ChainMode, CAN_CLASSIC};
    Can_Init(&config);
    CHECK(Can_SetControllerMode(0U, CAN_CS_STARTED) == E_OK);
    Can_MainFunction_Mode();
    CHECK(Can_SetControllerMode(0U, CAN_CS_STOPPED) == E_NOT_OK);
    for (uint32 i = 1U; i <= 32U; ++i) {
        CHECK(Delay_Ms(1U));
        Can_MainFunction_Write();
        Can_MainFunction_Read();
        CHECK(report.canChain == i && report.canReceived == i);
    }
    CHECK(Can_SetControllerMode(0U, CAN_CS_STOPPED) == E_OK);
    Can_MainFunction_Mode();
    Can_DeInit();
}

static void ChainEth(uint8 n, boolean confirm)
{
    Eth_BufIdxType index;
    uint16 size = 46U;
    uint8 *data;
    CHECK(Eth_ProvideTxBuffer(0U, 0U, &index, &data, &size) == BUFREQ_OK);
    for (uint8 i = 0U; i < size; ++i) { data[i] = n; }
    CHECK(Eth_Transmit(0U, index, 0x88B5U, confirm, size, local) == E_OK);
    CHECK(Eth_CancelTxBuffer(0U, index) == E_NOT_OK);
}

static void ChainEthTx(Eth_BufIdxType index, Std_ReturnType result)
{
    CHECK(result == E_OK && index == report.ethChain % 4U);
    ++report.ethChain;
    Eth_RxStatusType nested;
    Eth_Receive(0U, 0U, &nested);
    CHECK(nested == ETH_NOT_RECEIVED && Eth_SetControllerMode(0U, ETH_MODE_DOWN) == E_NOT_OK);
    if ((report.ethChain & 1U) != 0U) { ChainEth((uint8)(report.ethChain + 1U), TRUE); }
}

static void ChainEthRx(uint16 type, const uint8 *source, const uint8 *data, uint16 length)
{
    ++report.ethReceived;
    CHECK(type == 0x88B5U && source[0] == 2U && length == 46U && data[0] == report.ethReceived);
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_DOWN) == E_NOT_OK);
    Eth_TxConfirmation(0U);
    if ((data[0] & 1U) == 0U && data[0] < 32U) { ChainEth(data[0] + 1U, TRUE); }
    CHECK(data[45] == report.ethReceived);
}

__attribute__((noinline)) static void Test_EthCallbacks(void)
{
    const Eth_ConfigType config = {{2U, 0U, 0U, 0U, 0U, 1U}, ChainEthTx, ChainEthRx};
    Eth_Init(&config);
    Eth_BufIdxType index;
    uint16 size = 46U;
    uint8 *data;
    Det_Event event;
    Eth_RxStatusType status;
    Eth_Receive(0U, 0U, &status);
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.api == 11U && event.error == 5U);
    Eth_TxConfirmation(0U);
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.api == 12U && event.error == 5U);
    CHECK(Eth_Transmit(0U, 0U, 0x88B5U, TRUE, size, local) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.api == 10U && event.error == 5U);
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_ACTIVE) == E_OK);
    CHECK(Eth_ProvideTxBuffer(0U, 0U, &index, &data, &size) == BUFREQ_OK);
    CHECK(Eth_CancelTxBuffer(0U, index + 1U) == E_NOT_OK);
    CHECK(Eth_Transmit(0U, index + 1U, 0x88B5U, TRUE, size, local) == E_NOT_OK);
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.api == 10U && event.error == 4U);
    CHECK(Eth_CancelTxBuffer(0U, index) == E_OK && Eth_CancelTxBuffer(0U, index) == E_NOT_OK);
    CHECK(Eth_ProvideTxBuffer(0U, 0U, &index, &data, &size) == BUFREQ_OK);
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_DOWN) == E_OK);
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_ACTIVE) == E_OK);
    CHECK(Eth_Transmit(0U, index, 0x88B5U, TRUE, size, local) == E_NOT_OK);
    *(volatile uint32 *)0x40029104U &= ~1U;
    ChainEth(0U, TRUE);
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_DOWN) == E_OK);
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_ACTIVE) == E_OK);
    Eth_TxConfirmation(0U);
    CHECK(report.ethChain == 0U);
    ChainEth(1U, TRUE);
    for (uint32 n = 1U; n <= 33U; ++n) {
        if (n == 33U) { ChainEth(33U, FALSE); }
        CHECK(Delay_Ms(1U));
        Eth_TxConfirmation(0U);
        Eth_Receive(0U, 0U, &status);
        CHECK(status == ETH_RECEIVED || status == ETH_RECEIVED_MORE_DATA_AVAILABLE);
        CHECK(report.ethReceived == n && report.ethChain == (n == 33U ? 32U : n));
    }
    CHECK(Eth_ProvideTxBuffer(0U, 0U, &index, &data, &size) == BUFREQ_OK);
    CHECK(Eth_CancelTxBuffer(0U, index) == E_OK);
    CHECK(Eth_SetControllerMode(0U, ETH_MODE_DOWN) == E_OK);
}

__attribute__((noinline)) static void Test_Ownership(void)
{
    const Port_PinConfigType led = {GPIO_PIN_PD10, PORT_PIN_OUT, PORT_PULL_NONE, STD_LOW, FALSE};
    const Port_ConfigType single = {&led, 1U};
    const Pwm_ConfigType pwm = {500U, 0U, NULL};
    const Icu_ConfigType icu = {.edge = ICU_FALLING_EDGE};
    const Port_AlternatePinConfigType alt[] = {
        {GPIO_PIN_PD10, 0U, PORT_PULL_NONE, PORT_SPEED_LOW, PORT_OUTPUT_PUSH_PULL},
        {GPIO_PIN_PD13, 2U, PORT_PULL_NONE, PORT_SPEED_LOW, PORT_OUTPUT_PUSH_PULL}
    };
    Det_Event e;
    CHECK(Port_TryInit(&single));
    Icu_Init(&icu);
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.module == ICU_MODULE_ID && e.kind == DET_RUNTIME);
    CHECK(Port_TryInit(&Port_Config));
    Icu_Init(&icu);
    CHECK(!Port_TryInit(&single));
    CHECK(Det_ReadRecent(0U, &e) == E_OK && e.module == PORT_MODULE_ID && e.error == 0x0CU);
    Icu_DeInit();
    CHECK(Port_TryInit(&single) && Port_TryInit(&Port_Config));
    Dio_WriteChannel(GPIO_PIN_PD10, STD_HIGH);
    Pwm_Init(&pwm);
    uint32 moder = *(volatile uint32 *)0x58020C00U;
    CHECK((moder & (3U << 26U)) == (2U << 26U));
    CHECK(!Port_TryInit(&Port_Config) && !Port_ConfigureAlternate(alt, 2U));
    Port_RefreshPortDirection();
    CHECK(*(volatile uint32 *)0x58020C00U == moder && Dio_ReadChannel(GPIO_PIN_PD10) == STD_HIGH);
    Pwm_DeInit();
    CHECK(Port_TryInit(&Port_Config));
    CHECK((*(volatile uint32 *)0x58020C00U & (3U << 26U)) == (1U << 26U));
}

int main(void)
{
    while (testStart == 0U) {}
    extern void Test_PaintStack(void);
    Test_PaintStack();
    Test_Requirements();
    Test_Rtc();
    Test_Crc();
    Test_HardwareCrc();
    Test_Diagnostics();
    Test_Timers();
    Test_Sleep();
    Test_Heap();
    Test_Ocu();
    Test_Capture();
    Test_PwmNotifications();
    Test_Ownership();
    Test_IrqLoad();
    Test_Can();
    Test_CanFd();
    Test_CanCallbacks();
    Test_CanFifo();
    Test_Adc();
    Test_Serial();
    Test_SpiAsync();
    Port_SetPinDirection(PortConf_PortPin_B2, PORT_PIN_OUT);
    Det_Event event;
    CHECK(Det_ReadRecent(0U, &event) == E_OK && event.module == PORT_MODULE_ID && event.error == 0x0BU);
    const Port_PinConfigType led = {GPIO_PIN_PD10, PORT_PIN_OUT, PORT_PULL_DOWN, STD_LOW, TRUE};
    const Port_ConfigType cfg = {&led, 1U};
    Port_Init(&cfg);
    Port_SetPinDirection(led.pin, PORT_PIN_IN);
    Port_RefreshPortDirection();
    CHECK((*(volatile uint32 *)0x58020C00U & (3U << 20U)) == 0U);
    Port_SetPinDirection(led.pin, PORT_PIN_OUT);
    CHECK((*(volatile uint32 *)0x58020C00U & (3U << 20U)) == (1U << 20U));
    Port_Init(&Port_Config);
    Cdd_Lan8742_Status status;
    CHECK(Cdd_Lan8742_Init() == E_OK);
    CHECK(Cdd_Lan8742_GetStatus(&status) == E_OK);
    report.phy = status;
    Test_Eth();
    Test_EthCallbacks();
    uint8 id[3];
    CHECK(Cdd_Nor_Init() == CDD_NOR_OK && Cdd_Nor_ReadId(id) == CDD_NOR_OK);
    for (uint8 i = 0U; i < 3U; ++i) {
        report.id[i] = id[i];
    }
    CHECK(id[0] == 0xC2U && id[1] == 0x81U && id[2] == 0x39U);
    uint32 addr = BOARD_APP_STACK_START;
    while (addr < BOARD_APP_STACK_TOP && *(volatile uint32 *)addr == 0xD13CF58BU) {
        addr += 4U;
    }
    report.stackBytes = BOARD_APP_STACK_TOP - addr;
    CHECK(addr >= BOARD_APP_STACK_START + 128U);
    Test_Done();
    for (;;) {}
}
