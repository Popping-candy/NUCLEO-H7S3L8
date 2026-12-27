#include "Delay.h"
#include "Cdd_Nor.h"
#include "Mcu.h"
#include "Det.h"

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
static uint8 sector[CDD_NOR_SECTOR_SIZE];
static uint8 data[DATA_LEN];

__attribute__((noinline)) void FlsTest_Checkpoint(void)
{
    __asm volatile ("" ::: "memory");
}

static void Require(uint32 check, bool pass, Cdd_Nor_ResultType result)
{
    if (!pass) {
        flsTestFailure = check;
        flsTestResult = (uint32)result;
        FlsTest_Checkpoint();
        for (;;) {}
    }
}

#define EXPECT(check, expr, expected) do { \
    const Cdd_Nor_ResultType actual = (expr); \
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
    static const uint32 offsets[] = {0U, 0x00FFFF80U, CDD_NOR_SIZE - SAMPLE_LEN};
    Det_Init(NULL);
    Det_Start();
    Mcu_Init(&Mcu_Config);
    (void)Mcu_ApplyClock(MCU_CLOCK_PLL1_600MHZ, MCU_PLL_POLL_LIMIT);
    Require(1U, Delay_Init(), CDD_NOR_OK);
    EXPECT(2U, Cdd_Nor_Init(), CDD_NOR_OK);
    EXPECT(3U, Cdd_Nor_ReadId(flsTestId), CDD_NOR_OK);
    EXPECT(4U, Cdd_Nor_ReadSfdp(0U, flsTestSfdp, sizeof flsTestSfdp), CDD_NOR_OK);
    Require(5U, flsTestSfdp[0] == 'S' && flsTestSfdp[1] == 'F' &&
                flsTestSfdp[2] == 'D' && flsTestSfdp[3] == 'P', CDD_NOR_OK);
    for (uint32 i = 0U; i < SAMPLES; ++i) {
        EXPECT(6U + i, Cdd_Nor_Read(offsets[i], flsTestSamples[i], SAMPLE_LEN), CDD_NOR_OK);
    }
    EXPECT(9U, Cdd_Nor_Read(CDD_NOR_SIZE - 1U, sector, 2U), CDD_NOR_INVALID);
    EXPECT(10U, Cdd_Nor_Erase(1U, CDD_NOR_SECTOR_SIZE), CDD_NOR_INVALID);
    EXPECT(11U, Cdd_Nor_Erase(0U, CDD_NOR_SECTOR_SIZE - 1U), CDD_NOR_INVALID);
    EXPECT(12U, Cdd_Nor_Write(CDD_NOR_SIZE, data, 1U), CDD_NOR_INVALID);
    flsTestStage = 1U;
    FlsTest_Checkpoint();

    while (flsTestSector == UINT32_MAX) {}
    const uint32 offset = flsTestSector;
    /* 限定只在 Bank 3 的实验区操作，设备端再次核对空白与对齐。 */
    Require(13U, offset >= 0x01800000U && offset <= CDD_NOR_SIZE - CDD_NOR_SECTOR_SIZE &&
                 offset % CDD_NOR_SECTOR_SIZE == 0U, CDD_NOR_OK);
    EXPECT(14U, Cdd_Nor_Read(offset, sector, sizeof sector), CDD_NOR_OK);
    Require(15U, IsErased(), CDD_NOR_OK);
    for (uint32 i = 0U; i < sizeof data; ++i) {
        data[i] = (uint8)(i * 13U + 5U);
    }
    const uint32 start = 253U;
    EXPECT(16U, Cdd_Nor_Erase(offset, sizeof sector), CDD_NOR_OK);
    EXPECT(17U, Cdd_Nor_Write(offset + start, data, sizeof data), CDD_NOR_OK);
    EXPECT(18U, Cdd_Nor_Read(offset, sector, sizeof sector), CDD_NOR_OK);
    for (uint32 i = 0U; i < sizeof sector; ++i) {
        const uint8 expected = (i >= start && i - start < sizeof data) ? data[i - start] : 0xFFU;
        Require(19U, sector[i] == expected, CDD_NOR_OK);
    }
    EXPECT(20U, Cdd_Nor_Erase(offset, sizeof sector), CDD_NOR_OK);
    EXPECT(21U, Cdd_Nor_Read(offset, sector, sizeof sector), CDD_NOR_OK);
    Require(22U, IsErased(), CDD_NOR_OK);
    flsTestStage = 2U;
    FlsTest_Checkpoint();
    for (;;) {}
}
