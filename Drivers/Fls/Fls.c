#include "Fls.h"
#include "Efls_Drv.h"
#include "Det.h"

_Static_assert(FLS_TOTAL_SIZE == EFLS_REGION_SIZE && FLS_PAGE_SIZE == EFLS_WRITE_SIZE,
               "Fls geometry must match Efls");
extern const uint8 __efls_start[];
extern const uint8 __FLASH_BEGIN[];

typedef enum { ERASE = 1, WRITE = 2, READ = 7, COMPARE = 8, BLANK = 0x0A } Operation;
typedef struct {
    Operation op;
    uint32 address, remaining;
    const uint8 *source;
    uint8 *target;
    uint32 preflight;
} Fls_Job;

static Fls_Job job;
static MemIf_ModeType mode;
static bool processing;
static Fls_ConfigType callbacks;
static MemIf_StatusType status;
static MemIf_JobResultType result = MEMIF_JOB_FAILED;

static Std_ReturnType Fls_Reject(uint8 api, uint8 error)
{
    (void)Det_ReportError(FLS_MODULE_ID, 0U, api, error);
    return E_NOT_OK;
}

void Fls_Init(const Fls_ConfigType *config)
{
    if (status != MEMIF_UNINIT) {
        (void)Fls_Reject(0U, 0x0BU);
    } else if (config == NULL) {
        (void)Fls_Reject(0U, 1U);
    } else {
        callbacks = *config;
        mode = MEMIF_MODE_SLOW;
        status = MEMIF_IDLE;
        result = MEMIF_JOB_OK;
    }
}

static Std_ReturnType Fls_Submit(Operation op, uint32 address, uint32 length,
                                 const uint8 *source, uint8 *target)
{
    if (status == MEMIF_UNINIT) {
        return Fls_Reject(op, 5U);
    }
    if (status != MEMIF_IDLE) {
        (void)Det_ReportRuntimeError(FLS_MODULE_ID, 0U, op, 6U);
        return E_NOT_OK;
    }
    if (address >= FLS_TOTAL_SIZE || (op == ERASE && address != 0U) ||
        (op == WRITE && (address % FLS_PAGE_SIZE) != 0U)) {
        return Fls_Reject(op, 2U);
    }
    if (length == 0U || length > FLS_TOTAL_SIZE - address ||
        (op == WRITE && length % FLS_PAGE_SIZE != 0U) ||
        (op == ERASE && length != FLS_TOTAL_SIZE)) {
        return Fls_Reject(op, 3U);
    }
    if (op == WRITE || op == COMPARE || op == READ) {
        uintptr_t p = (uintptr_t)(op == READ ? target : source);
        if (p == 0U || p > UINTPTR_MAX - (length - 1U)) {
            return Fls_Reject(op, 4U);
        }
        uintptr_t first = (uintptr_t)(op == READ ? __FLASH_BEGIN : __efls_start);
        if (op != COMPARE && p < (uintptr_t)__efls_start + FLS_TOTAL_SIZE &&
            p + (length - 1U) >= first) {
            return Fls_Reject(op, 4U);
        }
    }
    if (!Efls_DrvAcquire()) {
        (void)Det_ReportRuntimeError(FLS_MODULE_ID, 0U, op, 6U);
        return E_NOT_OK;
    }
    job = (Fls_Job){op, address, length, source, target, op == WRITE ? length : 0U};
    result = MEMIF_JOB_PENDING;
    status = MEMIF_BUSY;
    return E_OK;
}

Std_ReturnType Fls_Erase(uint32 a, uint32 n) { return Fls_Submit(ERASE, a, n, NULL, NULL); }
Std_ReturnType Fls_BlankCheck(uint32 a, uint32 n) { return Fls_Submit(BLANK, a, n, NULL, NULL); }
Std_ReturnType Fls_Write(uint32 a, const uint8 *src, uint32 n)
{
    return Fls_Submit(WRITE, a, n, src, NULL);
}
Std_ReturnType Fls_Read(uint32 a, uint8 *dst, uint32 n)
{
    return Fls_Submit(READ, a, n, NULL, dst);
}
Std_ReturnType Fls_Compare(uint32 a, const uint8 *src, uint32 n)
{
    return Fls_Submit(COMPARE, a, n, src, NULL);
}

MemIf_StatusType Fls_GetStatus(void) { return status; }
MemIf_JobResultType Fls_GetJobResult(void)
{
    if (status == MEMIF_UNINIT) {
        (void)Fls_Reject(5U, 5U);
        return MEMIF_JOB_FAILED;
    }
    return result;
}

void Fls_SetMode(MemIf_ModeType requested)
{
    if (status == MEMIF_UNINIT) {
        (void)Fls_Reject(9U, 5U);
    } else if (status != MEMIF_IDLE) {
        (void)Det_ReportRuntimeError(FLS_MODULE_ID, 0U, 9U, 6U);
    } else if (requested != MEMIF_MODE_SLOW && requested != MEMIF_MODE_FAST) {
        (void)Fls_Reject(9U, 1U);
    } else {
        mode = requested;
    }
}

static void Fls_Finish(MemIf_JobResultType outcome)
{
    void (*notify)(void) = outcome == MEMIF_JOB_OK ? callbacks.jobEnd : callbacks.jobError;
    job = (Fls_Job){0};
    result = outcome;
    status = MEMIF_IDLE;
    Efls_DrvRelease();
    /* A completion may submit the next job. Only a subsequent scheduler
     * invocation may execute it, even if the callback tries to poll. */
    if (notify != NULL) { notify(); }
}

void Fls_Cancel(void)
{
    if (status == MEMIF_UNINIT) {
        (void)Fls_Reject(3U, 5U);
    } else if (status == MEMIF_BUSY) {
        if (processing) {
            (void)Det_ReportRuntimeError(FLS_MODULE_ID, 0U, 3U, 6U);
            return;
        }
        processing = true;
        Fls_Finish(MEMIF_JOB_CANCELED);
        processing = false;
    }
}

static uint8 Fls_RuntimeError(Efls_ResultType rc)
{
    if (rc == EFLS_TIMEOUT) { return 9U; }
    if (rc == EFLS_NOT_BLANK || (rc == EFLS_VERIFY_FAILED && job.op == ERASE)) { return 7U; }
    if (rc == EFLS_VERIFY_FAILED && job.op == WRITE) { return 8U; }
    return job.op == ERASE ? 1U : job.op == WRITE ? 2U : job.op == COMPARE ? 4U : 3U;
}

static void Fls_Step(void)
{
    const uint32 readBudget = mode == MEMIF_MODE_FAST ? FLS_READ_FAST : FLS_READ_NORMAL;
    const uint32 writeBudget = mode == MEMIF_MODE_FAST ? FLS_WRITE_FAST : FLS_WRITE_NORMAL;
    uint32 n = job.remaining > readBudget ? readBudget : job.remaining;
    Efls_ResultType rc;
    switch (job.op) {
    case READ: rc = Efls_DrvRead(job.address, job.target, n); break;
    case COMPARE: rc = Efls_DrvCompare(job.address, job.source, n); break;
    case BLANK: rc = Efls_DrvBlankCheck(job.address, n); break;
    case ERASE:
        n = job.remaining;
        rc = Efls_DrvErase(job.address, n);
        break;
    case WRITE:
        /* Inspect every page before changing even the first one. Keep the
         * region reserved across scheduler calls, including this preflight. */
        if (job.preflight != 0U) {
            n = job.preflight > readBudget ? readBudget : job.preflight;
            rc = Efls_DrvBlankCheck(job.address + job.remaining - job.preflight, n);
            if (rc == EFLS_OK) {
                job.preflight -= n;
                return;
            }
        } else {
            n = job.remaining > writeBudget ? writeBudget : job.remaining;
            rc = Efls_DrvWrite(job.address, job.source, n);
        }
        break;
    default: rc = EFLS_INVALID_ARGUMENT; break;
    }
    if ((job.op == COMPARE && rc == EFLS_VERIFY_FAILED) ||
        (job.op == BLANK && rc == EFLS_NOT_BLANK)) {
        Fls_Finish(MEMIF_BLOCK_INCONSISTENT);
    } else if (rc != EFLS_OK) {
        (void)Det_ReportRuntimeError(FLS_MODULE_ID, 0U, 6U, Fls_RuntimeError(rc));
        Fls_Finish(MEMIF_JOB_FAILED);
    } else if (job.remaining == n) {
        Fls_Finish(MEMIF_JOB_OK);
    } else {
        job.remaining -= n;
        job.address += n;
        if (job.source != NULL) { job.source += n; }
        if (job.target != NULL) { job.target += n; }
    }
}

void Fls_MainFunction(void)
{
    if (processing || status != MEMIF_BUSY) { return; }
    processing = true;
    Fls_Step();
    processing = false;
}

void Fls_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(FLS_MODULE_ID, 0U, 0x10U, 0x0AU);
        return;
    }
    *info = (Std_VersionInfoType){0U, FLS_MODULE_ID, 1U, 0U, 0U};
}
