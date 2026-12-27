#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "Efls.h"
#include "Fls.h"
#include "Mem.h"
#include "SchM_Mem.h"
#include "internal/Record_Format.h"
#include "Mcu.h"
#include "Det.h"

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
    uint32 jobEnds, jobErrors;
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

static uint32 completed;
static uint32 failed;
static bool chainRequest, callbackState;
static uint8 chainByte;
static void JobEnd(void)
{
    ++completed;
    if (chainRequest) {
        chainRequest = false;
        callbackState = Fls_GetStatus() == MEMIF_IDLE && Fls_GetJobResult() == MEMIF_JOB_OK &&
                        Fls_Read(0U, &chainByte, 1U) == E_OK;
        Fls_MainFunction();
    }
}
static void JobError(void) { ++failed; }

static MemIf_JobResultType Drain(void)
{
    for (uint32 i = 0U; i < 580U && Fls_GetStatus() == MEMIF_BUSY; ++i) {
        Fls_MainFunction();
    }
    return Fls_GetJobResult();
}

static bool Fls_Last(uint8 api, uint8 error, Det_Kind kind);

__attribute__((noinline)) static void RunJobs(void)
{
    const Fls_ConfigType cfg = {JobEnd, JobError};
    uint8 pattern[160];
    uint8 copy[sizeof pattern];
    memset(pattern, 0x5AU, sizeof pattern);
    CHECK(Fls_GetStatus(), MEMIF_UNINIT);
    CHECK(Fls_GetJobResult(), MEMIF_JOB_FAILED);
    CHECK(Fls_Last(5U, 5U, DET_DEVELOPMENT), true);
    Fls_SetMode(MEMIF_MODE_FAST);
    CHECK(Fls_Last(9U, 5U, DET_DEVELOPMENT), true);
    CHECK(Fls_Read(0U, copy, 1U), E_NOT_OK);
    Fls_Init(&cfg);
    CHECK(Fls_GetJobResult(), MEMIF_JOB_OK);
    CHECK(Fls_GetStatus(), MEMIF_IDLE);
    CHECK(Fls_Write(1U, pattern, 16U), E_NOT_OK);
    CHECK(Fls_Write(0U, __efls_start, 16U), E_NOT_OK);
    CHECK(Fls_Read(UINT32_MAX, copy, 1U), E_NOT_OK);
    CHECK(Fls_Erase(0U, FLS_TOTAL_SIZE), E_OK);
    CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    CHECK(Fls_Read(0U, copy, 1U), E_NOT_OK);
    Fls_Cancel();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_CANCELED);
    CHECK(Fls_Erase(0U, FLS_TOTAL_SIZE), E_OK);
    CHECK(Drain(), MEMIF_JOB_OK);
    CHECK(Fls_BlankCheck(0U, FLS_TOTAL_SIZE), E_OK);
    CHECK(Drain(), MEMIF_JOB_OK);
    CHECK(Fls_Write(0U, pattern, sizeof pattern), E_OK);
    Fls_MainFunction();
    CHECK(Fls_GetStatus(), MEMIF_BUSY);
    CHECK(Drain(), MEMIF_JOB_OK);
    CHECK(Fls_Read(0U, copy, sizeof copy), E_OK);
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    CHECK(Drain(), MEMIF_JOB_OK);
    CHECK(memcmp(pattern, copy, sizeof copy), 0);
    CHECK(Fls_Compare(0U, pattern, sizeof pattern), E_OK);
    CHECK(Drain(), MEMIF_JOB_OK);
    pattern[159] ^= 1U;
    CHECK(Fls_Compare(0U, pattern, sizeof pattern), E_OK);
    CHECK(Drain(), MEMIF_BLOCK_INCONSISTENT);
    CHECK(Fls_BlankCheck(0U, 1U), E_OK);
    CHECK(Drain(), MEMIF_BLOCK_INCONSISTENT);
    CHECK(Fls_Write(0U, pattern, sizeof pattern), E_OK);
    CHECK(Drain(), MEMIF_JOB_FAILED);
    CHECK(completed, 5U);
    CHECK(failed, 4U);
}

static bool Fls_Last(uint8 api, uint8 error, Det_Kind kind)
{
    Det_Event e;
    return Det_ReadRecent(0U, &e) == E_OK && e.module == FLS_MODULE_ID &&
           e.api == api && e.error == error && e.kind == kind;
}

__attribute__((noinline)) static void RunModes(void)
{
    static uint8 pattern[544], data[545];
    memset(pattern, 0xA6U, sizeof pattern);
    const uint32 base = 512U;
    CHECK(Fls_Last(6U, 7U, DET_RUNTIME), true);
    Fls_Init(NULL);
    CHECK(Fls_Last(0U, 0x0BU, DET_DEVELOPMENT), true);
    CHECK(Fls_GetJobResult(), MEMIF_JOB_FAILED);
    Fls_SetMode((MemIf_ModeType)2U);
    CHECK(Fls_Last(9U, 1U, DET_DEVELOPMENT), true);
    CHECK(Fls_BlankCheck(FLS_TOTAL_SIZE, 1U), E_NOT_OK);
    CHECK(Fls_Last(10U, 2U, DET_DEVELOPMENT), true);
    CHECK(Fls_BlankCheck(1U, FLS_TOTAL_SIZE), E_NOT_OK);
    CHECK(Fls_Last(10U, 3U, DET_DEVELOPMENT), true);
    CHECK(Fls_BlankCheck(base, sizeof pattern), E_OK);
    CHECK(Fls_GetStatus(), MEMIF_BUSY);
    CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    Fls_SetMode(MEMIF_MODE_FAST);
    CHECK(Fls_Last(9U, 6U, DET_RUNTIME), true);
    CHECK(Efls_Read(base, data, sizeof pattern), EFLS_BUSY);
    CHECK(Efls_Compare(base, pattern, 1U), EFLS_BUSY);
    CHECK(Efls_BlankCheck(base, 16U), EFLS_BUSY);
    CHECK(Efls_Write(base, pattern, 16U), EFLS_BUSY);
    CHECK(Efls_Erase(0U, EFLS_REGION_SIZE), EFLS_BUSY);
    for (uint8 i = 0U; i < 4U; ++i) {
        Fls_MainFunction();
        CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    }
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_OK);
    CHECK(Fls_GetStatus(), MEMIF_IDLE);
    CHECK(Efls_BlankCheck(base, sizeof pattern), EFLS_OK);
    /* A nonblank page in the last read chunk must protect every earlier page. */
    CHECK(Efls_Write(base + 528U, pattern, 16U), EFLS_OK);
    CHECK(Fls_Write(base, pattern, sizeof pattern), E_OK);
    for (uint8 i = 0U; i < 4U; ++i) {
        Fls_MainFunction();
        CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    }
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_FAILED);
    CHECK(Fls_Last(6U, 7U, DET_RUNTIME), true);
    CHECK(Efls_BlankCheck(base, 528U), EFLS_OK);

    /* No usable core clock at the point of programming. */
    CHECK(Fls_Write(base, pattern, 16U), E_OK);
    Fls_MainFunction();
    uint32 hz = SystemCoreClock;
    SystemCoreClock = 0U;
    Fls_MainFunction();
    SystemCoreClock = hz;
    CHECK(Fls_GetJobResult(), MEMIF_JOB_FAILED);
    CHECK(Fls_Last(6U, 2U, DET_RUNTIME), true);
    CHECK(Efls_BlankCheck(base, 16U), EFLS_OK);

    Fls_SetMode(MEMIF_MODE_FAST);
    CHECK(Fls_Write(base, pattern, 528U), E_OK);
    /* Two preflight chunks and one 64-byte programming step. */
    for (uint8 i = 0U; i < 3U; ++i) { Fls_MainFunction(); }
    CHECK(Fls_GetStatus(), MEMIF_BUSY);
    const uint32 errors = failed;
    Fls_Cancel();
    CHECK(failed, errors + 1U);
    CHECK(Fls_GetJobResult(), MEMIF_JOB_CANCELED);
    CHECK(Fls_GetStatus(), MEMIF_IDLE);
    Fls_Cancel();
    Fls_MainFunction();
    CHECK(failed, errors + 1U);
    CHECK(Fls_GetJobResult(), MEMIF_JOB_CANCELED);
    CHECK(Efls_Compare(base, pattern, 64U), EFLS_OK);
    CHECK(Efls_BlankCheck(base + 64U, 464U), EFLS_OK);
    CHECK(Fls_Write(base + 64U, pattern + 64U, 464U), E_OK);
    for (uint8 i = 0U; i < 8U; ++i) {
        Fls_MainFunction();
        CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    }
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_OK);
    CHECK(Fls_Read(base + 1U, data + 1U, 543U), E_OK);
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    CHECK(data[512U], 0xA6U);
    CHECK(data[513U], 0U);
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_OK);
    CHECK(memcmp(pattern + 1U, data + 1U, 543U), 0);
    CHECK(data[0U] | data[544U], 0U);
    CHECK(Fls_Compare(base + 1U, data + 1U, 543U), E_OK);
    chainRequest = true;
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    Fls_MainFunction();
    CHECK(callbackState, true);
    CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    CHECK(chainByte, 0U);
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_OK);
    CHECK(chainByte, 0x5AU);
    Fls_SetMode(MEMIF_MODE_SLOW);
    CHECK(Fls_Read(base, data, 129U), E_OK);
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_PENDING);
    Fls_MainFunction();
    CHECK(Fls_GetJobResult(), MEMIF_JOB_OK);
    CHECK(completed, 11U);
    CHECK(failed, 7U);
    eflsTest.jobEnds = completed;
    eflsTest.jobErrors = failed;
}

static bool Mem_Last(uint8 api, uint8 error)
{
    Det_Event e;
    return Det_ReadRecent(0U, &e) == E_OK && e.module == MEM_MODULE_ID && e.instance == 0U &&
           e.api == api && e.error == error && e.kind == DET_DEVELOPMENT;
}

__attribute__((noinline)) static void RunMem(void)
{
    const uint32 addr = MEM_DATA_BASE + 2048U;
    static _Alignas(16) uint8 pattern[32];
    uint8 data[32];
    memset(pattern, 0x69, sizeof pattern);
    memset(data, 0x24, sizeof data);
    Std_VersionInfoType version;
    Mem_GetVersionInfo(&version);
    CHECK(version.moduleID, 91U);
    Mem_GetVersionInfo(NULL);
    CHECK(Mem_Last(2U, 2U), true);
    Mem_MainFunction();
    CHECK(Mem_Read(0U, addr, data, 1U), E_NOT_OK);
    CHECK(Mem_Last(5U, 1U), true);
    const Mem_ConfigType invalid = {0};
    Mem_Init(&invalid);
    CHECK(Mem_Last(1U, 2U), true);
    Mem_Init(NULL);
    CHECK(Mem_GetJobResult(0U), MEM_JOB_OK);
    CHECK(Mem_GetJobResult(1U), MEM_JOB_FAILED);
    CHECK(Mem_Last(4U, 5U), true);
    CHECK(Mem_Read(UINT32_MAX, addr, data, 1U), E_NOT_OK);
    CHECK(Mem_Last(5U, 5U), true);
    CHECK(Mem_Read(0U, addr, NULL, 1U), E_NOT_OK);
    CHECK(Mem_Last(5U, 2U), true);
    CHECK(Mem_Read(0U, 0U, data, 1U), E_NOT_OK);
    CHECK(Mem_Last(5U, 3U), true);
    CHECK(Mem_Read(0U, MEM_DATA_BASE + MEM_SECTOR_BYTES - 1U, data, 2U), E_NOT_OK);
    CHECK(Mem_Last(5U, 4U), true);
    CHECK(Mem_Read(0U, addr, data, UINT32_MAX), E_NOT_OK);
    CHECK(Mem_Read(0U, addr, (uint8 *)__FLASH_BEGIN, 1U), E_NOT_OK);
    CHECK(Mem_Write(1U, addr, pattern, 16U), E_NOT_OK);
    CHECK(Mem_Last(6U, 5U), true);
    CHECK(Mem_Write(0U, addr, NULL, 16U), E_NOT_OK);
    CHECK(Mem_Last(6U, 2U), true);
    CHECK(Mem_Write(0U, addr, pattern + 1U, 16U), E_NOT_OK);
    CHECK(Mem_Write(0U, addr, __efls_start, 16U), E_NOT_OK);
    CHECK(Mem_Write(0U, addr + 1U, pattern, 16U), E_NOT_OK);
    CHECK(Mem_Last(6U, 3U), true);
    CHECK(Mem_Write(0U, addr, pattern, 15U), E_NOT_OK);
    CHECK(Mem_Last(6U, 4U), true);
    CHECK(Mem_Write(0U, addr, pattern, 32U), E_NOT_OK);
    CHECK(Mem_Erase(1U, MEM_DATA_BASE, MEM_SECTOR_BYTES), E_NOT_OK);
    CHECK(Mem_Last(7U, 5U), true);
    CHECK(Mem_Erase(0U, addr, MEM_SECTOR_BYTES), E_NOT_OK);
    CHECK(Mem_Last(7U, 3U), true);
    CHECK(Mem_Erase(0U, MEM_DATA_BASE, 1U), E_NOT_OK);
    CHECK(Mem_Last(7U, 4U), true);
    CHECK(Mem_BlankCheck(1U, addr, 1U), E_NOT_OK);
    CHECK(Mem_Last(9U, 5U), true);
    CHECK(Mem_BlankCheck(0U, MEM_DATA_BASE - 1U, 1U), E_NOT_OK);
    CHECK(Mem_Last(9U, 3U), true);
    CHECK(Mem_BlankCheck(0U, addr, 0U), E_NOT_OK);
    CHECK(Mem_Last(9U, 4U), true);
    CHECK(Mem_BlankCheck(0U, addr, MEM_READ_BYTES + 1U), E_NOT_OK);
    CHECK(Mem_Suspend(1U), E_NOT_OK);
    CHECK(Mem_Last(12U, 5U), true);
    CHECK(Mem_Resume(1U), E_NOT_OK);
    CHECK(Mem_Last(13U, 5U), true);
    CHECK(Mem_Suspend(0U), E_MEM_SERVICE_NOT_AVAIL);
    CHECK(Mem_Resume(0U), E_MEM_SERVICE_NOT_AVAIL);
    uint32 n = 1U;
    CHECK(Mem_HwSpecificService(1U, 0U, data, &n), E_NOT_OK);
    CHECK(Mem_Last(10U, 5U), true);
    CHECK(Mem_HwSpecificService(0U, 0U, data, NULL), E_NOT_OK);
    CHECK(Mem_Last(10U, 2U), true);
    CHECK(Mem_HwSpecificService(0U, 0U, data, &n), E_MEM_SERVICE_NOT_AVAIL);

    CHECK(Mem_Write(0U, addr, pattern, 16U), E_OK);
    CHECK(Mem_GetJobResult(0U), MEM_JOB_PENDING);
    CHECK(Mem_Read(0U, addr, data, 1U), E_NOT_OK);
    CHECK(Mem_Last(5U, 6U), true);
    CHECK(Mem_Write(0U, addr, pattern, 16U), E_NOT_OK);
    CHECK(Mem_Last(6U, 6U), true);
    CHECK(Mem_Erase(0U, MEM_DATA_BASE, MEM_SECTOR_BYTES), E_NOT_OK);
    CHECK(Mem_Last(7U, 6U), true);
    CHECK(Mem_BlankCheck(0U, addr, 1U), E_NOT_OK);
    CHECK(Mem_Last(9U, 6U), true);
    CHECK(Efls_Read(0U, data, 1U), EFLS_BUSY);
    CHECK(Fls_Read(0U, data, 1U), E_NOT_OK);
    Cdd_RecordType other;
    CHECK(Cdd_Record_ReadLatest(&other), CDD_RECORD_BUSY);
    Mem_PropagateError(1U);
    CHECK(Mem_Last(8U, 5U), true);
    CHECK(Mem_GetJobResult(0U), MEM_JOB_PENDING);
    Mem_PropagateError(0U);
    Mem_MainFunction();
    CHECK(Mem_GetJobResult(0U), MEM_ECC_UNCORRECTED);
    CHECK(Efls_BlankCheck(2048U, 16U), EFLS_OK);
    CHECK(Fls_Read(0U, data, 1U), E_OK);
    CHECK(Mem_Read(0U, addr, data, 1U), E_NOT_OK);
    Mem_DeInit();
    CHECK(Efls_BlankCheck(2048U, 16U), EFLS_BUSY);
    Fls_Cancel();
    Mem_Init(NULL);
    CHECK(Mem_Write(0U, addr, pattern, 16U), E_OK);
    Mem_DeInit();
    Mem_MainFunction();
    CHECK(Efls_BlankCheck(2048U, 16U), EFLS_OK);
    Mem_Init(NULL);
    CHECK(Mem_BlankCheck(0U, addr, MEM_READ_BYTES), E_OK);
    Mem_MainFunction();
    CHECK(Mem_GetJobResult(0U), MEM_JOB_OK);
    CHECK(Mem_Write(0U, addr, pattern, 16U), E_OK);
    Mem_MainFunction();
    CHECK(Mem_GetJobResult(0U), MEM_JOB_OK);
    CHECK(Mem_Write(0U, addr, pattern, 16U), E_OK);
    Mem_MainFunction();
    CHECK(Mem_GetJobResult(0U), MEM_JOB_FAILED);
    CHECK(Mem_BlankCheck(0U, addr, 16U), E_OK);
    Mem_MainFunction();
    CHECK(Mem_GetJobResult(0U), MEM_INCONSISTENT);
    CHECK(Mem_Read(0U, addr + 1U, data + 1U, 16U), E_OK);
    CHECK(data[1], 0x24U);
    Mem_MainFunction();
    CHECK(Mem_GetJobResult(0U), MEM_JOB_OK);
    CHECK(memcmp(data + 1U, pattern, 15U), 0);
    CHECK(data[16], 0xFFU);
    CHECK(data[17], 0x24U);
}

static void RunRecords(void)
{
    const Cdd_RecordType first = {{1U, 2U, 3U}};
    const Cdd_RecordType second = {{9U, 8U, 7U}};
    Cdd_RecordType output = {{0}};
    Record_Slot commit, torn;
    Record_Encode(&commit, 1U, &second);
    CHECK(Record_Valid(&commit, 1U), true);
    CHECK(Record_Valid(&commit, 2U), false);
    /* Model interruption after every byte, then all single-bit corruptions. */
    for (uint32 n = 0U; n < sizeof commit; ++n) {
        memset(&torn, 0xFF, sizeof torn);
        memcpy(&torn, &commit, n);
        CHECK(Record_Valid(&torn, 1U), memcmp(&torn, &commit, sizeof torn) == 0);
    }
    for (uint32 bit = 0U; bit < sizeof commit * 8U; ++bit) {
        torn = commit;
        ((uint8 *)&torn)[bit / 8U] ^= (uint8)(1U << (bit % 8U));
        CHECK(Record_Valid(&torn, 1U), false);
    }
    CHECK(Cdd_Record_Append(&first), CDD_RECORD_CORRUPT);
    CHECK(Mem_Erase(0U, MEM_DATA_BASE, MEM_SECTOR_BYTES), E_OK);
    CHECK(Mem_GetJobResult(0U), MEM_JOB_PENDING);
    Mem_MainFunction();
    CHECK(Mem_GetJobResult(0U), MEM_JOB_OK);
    CHECK(Efls_BlankCheck(0U, EFLS_REGION_SIZE), EFLS_OK);
    CHECK(Cdd_Record_ReadLatest(&output), CDD_RECORD_EMPTY);
    CHECK(Cdd_Record_Append(&first), CDD_RECORD_OK);
    CHECK(Cdd_Record_ReadLatest(&output), CDD_RECORD_OK);
    CHECK(memcmp(&output, &first, sizeof output), 0);
    CHECK(Efls_Write(sizeof commit, &commit, EFLS_WRITE_SIZE), EFLS_OK);
    CHECK(Cdd_Record_ReadLatest(&output), CDD_RECORD_RECOVERED);
    CHECK(memcmp(&output, &first, sizeof output), 0);
    CHECK(Cdd_Record_Append(&second), CDD_RECORD_OK);
    CHECK(Efls_BlankCheck(sizeof commit + EFLS_WRITE_SIZE, EFLS_WRITE_SIZE), EFLS_OK);
    CHECK(Cdd_Record_ReadLatest(&output), CDD_RECORD_OK);
    CHECK(memcmp(&output, &second, sizeof output), 0);
    CHECK(Fls_Read(0U, output.bytes, sizeof output.bytes), E_OK);
    CHECK(Cdd_Record_Append(&first), CDD_RECORD_BUSY);
    CHECK(Drain(), MEMIF_JOB_OK);
    Record_Encode(&commit, CDD_RECORD_CAPACITY - 1U, &first);
    CHECK(Efls_Write(EFLS_REGION_SIZE - sizeof commit, &commit, sizeof commit), EFLS_OK);
    CHECK(Cdd_Record_Append(&second), CDD_RECORD_FULL);
    CHECK(Cdd_Record_ReadLatest(&output), CDD_RECORD_OK);
    CHECK(memcmp(&output, &first, sizeof output), 0);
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
    Det_Init(NULL);
    Det_Start();
    Mcu_Init(&Mcu_Config);
    (void)Mcu_ApplyClock(MCU_CLOCK_PLL1_600MHZ, MCU_PLL_POLL_LIMIT);

    while (eflsTestStart != 1U) {
    }

    eflsTest.backupStatus = Efls_Read(0U, savedSector, sizeof savedSector);
    if (eflsTest.backupStatus == EFLS_OK) {
        RunCases();
        if (eflsTest.failureLine == 0U) {
            RunJobs();
        }
        if (eflsTest.failureLine == 0U) {
            RunModes();
        }
        if (eflsTest.failureLine == 0U) {
            RunMem();
            if (eflsTest.failureLine == 0U) { RunRecords(); }
            Mem_DeInit();
        }
        if (Fls_GetStatus() == MEMIF_BUSY) { Fls_Cancel(); }
        eflsTest.restoreStatus = RestoreSector();
    }
    EflsTest_Done();
}
