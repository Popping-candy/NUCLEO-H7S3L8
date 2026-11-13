#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "Efls.h"
#include "Mcu.h"

extern const uint8 __FLASH_BEGIN[];
extern const uint8 __efls_start[];

/* 由 GDB 写入启动标志。刷入测试镜像或复位后默认等待。 */
volatile uint32 eflsTestStart;
volatile struct {
    uint32 checks;
    uint32 failureLine;
    uint32 expected;
    uint32 actual;
    Efls_ResultType backupStatus;
    Efls_ResultType restoreStatus;
} eflsTest;

static uint8 savedSector[EFLS_REGION_SIZE];

static bool Check(uint32 actual, uint32 expected, uint32 line)
{
    ++eflsTest.checks;
    if (actual == expected) {
        return true;
    }
    eflsTest.failureLine = line;
    eflsTest.expected = expected;
    eflsTest.actual = actual;
    return false;
}

#define CHECK(actual, expected) do { \
    if (!Check((uint32)(actual), (uint32)(expected), __LINE__)) { return; } \
} while (0)

static void RunCases(void)
{
    const uint32 last = EFLS_REGION_SIZE - EFLS_WRITE_SIZE;
    const uint8 *wrapped = (const uint8 *)(UINTPTR_MAX - 7U);
    uint8 buffer[EFLS_WRITE_SIZE];
    _Alignas(uint16) uint8 source[3U * EFLS_WRITE_SIZE + 1U];
    uint8 *pattern = source + 1U;

    /* 空区间可以位于分区末端。非空区间、回绕地址及 Flash 目的缓冲区均须校验。 */
    CHECK(Efls_Read(EFLS_REGION_SIZE, NULL, 0U), EFLS_OK);
    CHECK(Efls_BlankCheck(EFLS_REGION_SIZE, 0U), EFLS_OK);
    CHECK(Efls_Compare(EFLS_REGION_SIZE, NULL, 0U), EFLS_OK);
    CHECK(Efls_Read(EFLS_REGION_SIZE, buffer, 1U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Read(UINT32_MAX, buffer, 2U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Read(last, buffer, UINT32_MAX), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Read(0U, NULL, 1U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Read(0U, (void *)wrapped, EFLS_WRITE_SIZE), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Read(0U, (void *)__FLASH_BEGIN, 1U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Read(0U, (void *)__efls_start, 1U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_BlankCheck(EFLS_REGION_SIZE + 1U, 0U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Compare(0U, NULL, 1U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Compare(0U, wrapped, EFLS_WRITE_SIZE), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Compare(last, buffer, EFLS_WRITE_SIZE + 1U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Erase(1U, EFLS_SECTOR_SIZE), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Erase(0U, EFLS_SECTOR_SIZE - 1U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Write(0U, buffer, 0U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Write(0U, NULL, EFLS_WRITE_SIZE), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Write(1U, buffer, EFLS_WRITE_SIZE), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Write(0U, buffer, EFLS_WRITE_SIZE - 1U), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Write(last, buffer, 2U * EFLS_WRITE_SIZE), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Write(0U, __efls_start, EFLS_WRITE_SIZE), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Write(0U, (const void *)((uintptr_t)__efls_start - 8U), EFLS_WRITE_SIZE),
          EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Write(0U, wrapped, EFLS_WRITE_SIZE), EFLS_INVALID_ARGUMENT);
    CHECK(Efls_Compare(0U, savedSector, sizeof savedSector), EFLS_OK);

    /* 模拟无有效核心频率。擦除应在修改控制器前返回。 */
    const uint32 coreHz = SystemCoreClock;
    const uint32 flags = Efls_GetLastFlashFlags();
    SystemCoreClock = 0U;
    const Efls_ResultType eraseWithoutClock = Efls_Erase(0U, EFLS_SECTOR_SIZE);
    SystemCoreClock = coreHz;
    CHECK(eraseWithoutClock, EFLS_TIMEBASE_UNAVAILABLE);
    CHECK(Efls_GetLastFlashFlags(), flags);
    CHECK(Efls_Compare(0U, savedSector, sizeof savedSector), EFLS_OK);

    CHECK(Efls_Erase(0U, EFLS_SECTOR_SIZE), EFLS_OK);
    CHECK(Efls_BlankCheck(0U, EFLS_REGION_SIZE), EFLS_OK);
    memset(buffer, 0xFF, sizeof buffer);
    CHECK(Efls_Compare(last, buffer, sizeof buffer), EFLS_OK);
    CHECK(Efls_Write(last, buffer, sizeof buffer), EFLS_OK);

    /* 多 Flash word、非对齐源、以及中间全 FF 的跳过行为。 */
    memset(pattern, 0xFF, sizeof source - 1U);
    for (uint32 i = 0U; i < EFLS_WRITE_SIZE; ++i) {
        pattern[i] = (uint8)(0x10U + i);
        pattern[2U * EFLS_WRITE_SIZE + i] = (uint8)(0xA0U + i);
    }
    CHECK(Efls_Compare(0U, pattern, EFLS_WRITE_SIZE), EFLS_VERIFY_FAILED);
    SystemCoreClock = 0U;
    const Efls_ResultType programWithoutClock = Efls_Write(0U, pattern, EFLS_WRITE_SIZE);
    SystemCoreClock = coreHz;
    CHECK(programWithoutClock, EFLS_TIMEBASE_UNAVAILABLE);
    CHECK(Efls_BlankCheck(0U, EFLS_WRITE_SIZE), EFLS_OK);
    CHECK(Efls_Write(0U, pattern, sizeof source - 1U), EFLS_OK);
    CHECK(Efls_Compare(0U, pattern, sizeof source - 1U), EFLS_OK);
    CHECK(Efls_BlankCheck(0U, EFLS_WRITE_SIZE), EFLS_NOT_BLANK);
    CHECK(Efls_Read(3U, buffer, sizeof buffer), EFLS_OK);
    CHECK(memcmp(buffer, pattern + 3U, sizeof buffer) == 0, true);
    CHECK(Efls_BlankCheck(EFLS_WRITE_SIZE, EFLS_WRITE_SIZE), EFLS_OK);
    CHECK(Efls_Write(EFLS_WRITE_SIZE, pattern, EFLS_WRITE_SIZE), EFLS_OK);
    CHECK(Efls_Compare(EFLS_WRITE_SIZE, pattern, EFLS_WRITE_SIZE), EFLS_OK);

    /* 最后一块与末字节。预检发现任一块已写入时，前面的空块也应保持擦除态。 */
    CHECK(Efls_Write(last, pattern + 2U * EFLS_WRITE_SIZE, EFLS_WRITE_SIZE), EFLS_OK);
    CHECK(Efls_Read(EFLS_REGION_SIZE - 1U, buffer, 1U), EFLS_OK);
    CHECK(buffer[0], pattern[3U * EFLS_WRITE_SIZE - 1U]);
    const uint32 lastProgramFlags = Efls_GetLastFlashFlags();
    CHECK(Efls_Write(last, pattern, EFLS_WRITE_SIZE), EFLS_NOT_BLANK);
    CHECK(Efls_Write(last - EFLS_WRITE_SIZE, pattern, 2U * EFLS_WRITE_SIZE), EFLS_NOT_BLANK);
    CHECK(Efls_BlankCheck(last - EFLS_WRITE_SIZE, EFLS_WRITE_SIZE), EFLS_OK);
    CHECK(Efls_Compare(last, pattern + 2U * EFLS_WRITE_SIZE, EFLS_WRITE_SIZE), EFLS_OK);
    CHECK(Efls_GetLastFlashFlags(), lastProgramFlags);
}

static Efls_ResultType RestoreSector(void)
{
    Efls_ResultType result = Efls_Compare(0U, savedSector, sizeof savedSector);
    if (result != EFLS_VERIFY_FAILED) {
        return result;
    }
    result = Efls_Erase(0U, EFLS_SECTOR_SIZE);
    if (result == EFLS_OK) {
        result = Efls_Write(0U, savedSector, sizeof savedSector);
    }
    if (result == EFLS_OK) {
        result = Efls_Compare(0U, savedSector, sizeof savedSector);
    }
    return result;
}

/* 调试器在此处读取 eflsTest 和控制器寄存器。 */
__attribute__((noinline))
static _Noreturn void EflsTest_Done(void)
{
    for (;;) {
        __asm volatile ("nop");
    }
}

int main(void)
{
    Mcu_Init();
    if (Mcu_InitClock(MCU_CLOCK_PLL1_600MHZ) == MCU_CLOCK_OK) {
        (void)Mcu_DistributePllClock();
    }

    while (eflsTestStart != 1U) {
    }

    eflsTest.backupStatus = Efls_Read(0U, savedSector, sizeof savedSector);
    if (eflsTest.backupStatus == EFLS_OK) {
        RunCases();
        eflsTest.restoreStatus = RestoreSector();
    }
    EflsTest_Done();
}
