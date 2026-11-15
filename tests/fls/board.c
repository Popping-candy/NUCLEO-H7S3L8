#include "Delay.h"
#include "Fls.h"
#include "Mcu.h"

#define SAMPLES 3U
#define SAMPLE_LEN 256U
#define DATA_LEN 550U

/* 先运行只读阶段。在 GDB 中核对样本后才写入 flsTestSector 并放行。 */
volatile uint32 flsTestSector = UINT32_MAX;
volatile uint32 flsTestStage;
volatile uint32 flsTestFailure;
volatile uint32 flsTestResult;
uint8 flsTestId[3];
uint8 flsTestSfdp[16];
uint8 flsTestSamples[SAMPLES][SAMPLE_LEN];
static uint8 sector[FLS_SECTOR_SIZE];
static uint8 data[DATA_LEN];

__attribute__((noinline)) void FlsTest_Checkpoint(void)
{
    __asm volatile ("" ::: "memory");
}

static void Require(uint32 check, bool pass, Fls_ResultType result)
{
    if (!pass) {
        flsTestFailure = check;
        flsTestResult = (uint32)result;
        FlsTest_Checkpoint();
        for (;;) {}
    }
}

#define EXPECT(check, expr, expected) do { \
    const Fls_ResultType actual = (expr); \
    Require((check), actual == (expected), actual); \
} while (0)

static bool IsErased(void)
{
    for (uint32 i = 0U; i < sizeof sector; ++i) {
        if (sector[i] != 0xFFU) {
            return false;
        }
    }
    return true;
}

int main(void)
{
    static const uint32 offsets[] = {0U, 0x00FFFF80U, FLS_SIZE - SAMPLE_LEN};
    Mcu_Init();
    if (Mcu_InitClock(MCU_CLOCK_PLL1_600MHZ) == MCU_CLOCK_OK) {
        (void)Mcu_DistributePllClock();
    }
    Require(1U, Delay_Init(), FLS_OK);
    EXPECT(2U, Fls_Init(), FLS_OK);
    EXPECT(3U, Fls_ReadId(flsTestId), FLS_OK);
    EXPECT(4U, Fls_ReadSfdp(0U, flsTestSfdp, sizeof flsTestSfdp), FLS_OK);
    Require(5U, flsTestSfdp[0] == 'S' && flsTestSfdp[1] == 'F' &&
                flsTestSfdp[2] == 'D' && flsTestSfdp[3] == 'P', FLS_OK);
    for (uint32 i = 0U; i < SAMPLES; ++i) {
        EXPECT(6U + i, Fls_Read(offsets[i], flsTestSamples[i], SAMPLE_LEN), FLS_OK);
    }
    EXPECT(9U, Fls_Read(FLS_SIZE - 1U, sector, 2U), FLS_INVALID);
    EXPECT(10U, Fls_Erase(1U, FLS_SECTOR_SIZE), FLS_INVALID);
    EXPECT(11U, Fls_Erase(0U, FLS_SECTOR_SIZE - 1U), FLS_INVALID);
    EXPECT(12U, Fls_Write(FLS_SIZE, data, 1U), FLS_INVALID);
    flsTestStage = 1U;
    FlsTest_Checkpoint();

    while (flsTestSector == UINT32_MAX) {}
    const uint32 offset = flsTestSector;
    /* 限定只在 Bank 3 的实验区操作，设备端再次核对空白与对齐。 */
    Require(13U, offset >= 0x01800000U && offset <= FLS_SIZE - FLS_SECTOR_SIZE &&
                 offset % FLS_SECTOR_SIZE == 0U, FLS_OK);
    EXPECT(14U, Fls_Read(offset, sector, sizeof sector), FLS_OK);
    Require(15U, IsErased(), FLS_OK);
    for (uint32 i = 0U; i < sizeof data; ++i) {
        data[i] = (uint8)(i * 13U + 5U);
    }
    const uint32 start = 253U;
    EXPECT(16U, Fls_Erase(offset, sizeof sector), FLS_OK);
    EXPECT(17U, Fls_Write(offset + start, data, sizeof data), FLS_OK);
    EXPECT(18U, Fls_Read(offset, sector, sizeof sector), FLS_OK);
    for (uint32 i = 0U; i < sizeof sector; ++i) {
        const uint8 expected = (i >= start && i - start < sizeof data) ? data[i - start] : 0xFFU;
        Require(19U, sector[i] == expected, FLS_OK);
    }
    EXPECT(20U, Fls_Erase(offset, sizeof sector), FLS_OK);
    EXPECT(21U, Fls_Read(offset, sector, sizeof sector), FLS_OK);
    Require(22U, IsErased(), FLS_OK);
    flsTestStage = 2U;
    FlsTest_Checkpoint();
    for (;;) {}
}
