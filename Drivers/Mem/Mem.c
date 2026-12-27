#include "Mem.h"
#include "SchM_Mem.h"
#include "Efls_Drv.h"
#include "Det.h"

_Static_assert(MEM_SECTOR_BYTES == EFLS_SECTOR_SIZE && MEM_PAGE_BYTES == EFLS_WRITE_SIZE,
               "Mem and Efls must describe the same geometry");
_Static_assert(MEM_DATA_BASE % MEM_SECTOR_BYTES == 0U && MEM_READ_BYTES <= MEM_SECTOR_BYTES,
               "Invalid physical driver range");

extern const uint8 __efls_start[];
extern const uint8 __FLASH_BEGIN[];
typedef enum { MEM_READ = 5, MEM_WRITE = 6, MEM_ERASE = 7, MEM_BLANK = 9 } Mem_Op;
typedef struct {
    Mem_Op op;
    uint32 offset, length;
    const uint8 *source;
    uint8 *target;
} Mem_Request;

static Mem_Request request;
static bool initialized;
static MemAcc_MemJobResultType result = MEM_JOB_FAILED;

static Std_ReturnType Mem_Error(uint8 api, uint8 code)
{
    (void)Det_ReportError(MEM_MODULE_ID, MEM_INSTANCE, api, code);
    return E_NOT_OK;
}

static bool Mem_Check(Mem_InstanceIdType id, uint8 api)
{
    if (!initialized || id != MEM_INSTANCE) {
        (void)Mem_Error(api, initialized ? 5U : 1U);
        return false;
    }
    return true;
}

void Mem_Init(const Mem_ConfigType *config)
{
    if (config != NULL) {
        (void)Mem_Error(1U, 2U);
    } else if ((uintptr_t)__efls_start != MEM_DATA_BASE) {
        (void)Mem_Error(1U, 3U);
    } else if (result == MEM_JOB_PENDING) {
        (void)Mem_Error(1U, 6U);
    } else {
        result = MEM_JOB_OK;
        initialized = true;
    }
}

static void Mem_Finish(MemAcc_MemJobResultType outcome)
{
    const bool acquired = result == MEM_JOB_PENDING;
    request = (Mem_Request){0};
    result = outcome;
    if (acquired) { Efls_DrvRelease(); }
}

void Mem_DeInit(void)
{
    if (Mem_Check(MEM_INSTANCE, 11U)) {
        Mem_Finish(MEM_JOB_FAILED);
        initialized = false;
    }
}

void Mem_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) { (void)Mem_Error(2U, 2U); return; }
    *info = (Std_VersionInfoType){0U, MEM_MODULE_ID, 1U, 0U, 0U};
}

MemAcc_MemJobResultType Mem_GetJobResult(Mem_InstanceIdType id)
{
    return Mem_Check(id, 4U) ? result : MEM_JOB_FAILED;
}

void Mem_PropagateError(Mem_InstanceIdType id)
{
    /* Foreground error input between physical operations. No NMI recovery. */
    if (Mem_Check(id, 8U)) { Mem_Finish(MEM_ECC_UNCORRECTED); }
}

Std_ReturnType Mem_Suspend(Mem_InstanceIdType id)
{
    return Mem_Check(id, 12U) ? E_MEM_SERVICE_NOT_AVAIL : E_NOT_OK;
}

Std_ReturnType Mem_Resume(Mem_InstanceIdType id)
{
    return Mem_Check(id, 13U) ? E_MEM_SERVICE_NOT_AVAIL : E_NOT_OK;
}

Std_ReturnType Mem_HwSpecificService(Mem_InstanceIdType id, Mem_HwServiceIdType service,
                                     Mem_DataType *data, Mem_LengthType *length)
{
    (void)service;
    if (!Mem_Check(id, 10U)) { return E_NOT_OK; }
    if (data == NULL || length == NULL) { return Mem_Error(10U, 2U); }
    return E_MEM_SERVICE_NOT_AVAIL;
}

static Std_ReturnType Mem_Submit(Mem_InstanceIdType id, Mem_Op op, uint32 address,
                                 uint32 n, const uint8 *source, uint8 *target)
{
    if (!Mem_Check(id, op)) { return E_NOT_OK; }
    if (result == MEM_JOB_PENDING) { return Mem_Error(op, 6U); }
    if (address < MEM_DATA_BASE || address - MEM_DATA_BASE >= MEM_SECTOR_BYTES ||
        (op == MEM_WRITE && address % MEM_PAGE_BYTES != 0U) ||
        (op == MEM_ERASE && address != MEM_DATA_BASE)) { return Mem_Error(op, 3U); }
    const uint32 offset = address - MEM_DATA_BASE;
    if (n == 0U || n > MEM_SECTOR_BYTES - offset ||
        (op == MEM_WRITE && n != MEM_PAGE_BYTES) ||
        (op == MEM_ERASE && n != MEM_SECTOR_BYTES) ||
        ((op == MEM_READ || op == MEM_BLANK) && n > MEM_READ_BYTES)) { return Mem_Error(op, 4U); }

    if (op == MEM_WRITE || op == MEM_READ) {
        uintptr_t p = (uintptr_t)(op == MEM_WRITE ? source : target);
        uintptr_t low = op == MEM_WRITE ? MEM_DATA_BASE : (uintptr_t)__FLASH_BEGIN;
        if (p == 0U || p > UINTPTR_MAX - (n - 1U) ||
            (op == MEM_WRITE && p % MEM_PAGE_BYTES != 0U) ||
            (p < MEM_DATA_BASE + MEM_SECTOR_BYTES && p + (n - 1U) >= low)) {
            return Mem_Error(op, 2U);
        }
    }
    if (!Efls_DrvAcquire()) { return Mem_Error(op, 6U); }
    request = (Mem_Request){op, offset, n, source, target};
    result = MEM_JOB_PENDING;
    return E_OK;
}

Std_ReturnType Mem_Read(Mem_InstanceIdType id, uint32 address, uint8 *data, uint32 n)
{
    return Mem_Submit(id, MEM_READ, address, n, NULL, data);
}

Std_ReturnType Mem_Write(Mem_InstanceIdType id, uint32 address, const uint8 *data, uint32 n)
{
    return Mem_Submit(id, MEM_WRITE, address, n, data, NULL);
}

Std_ReturnType Mem_Erase(Mem_InstanceIdType id, uint32 address, uint32 n)
{
    return Mem_Submit(id, MEM_ERASE, address, n, NULL, NULL);
}

Std_ReturnType Mem_BlankCheck(Mem_InstanceIdType id, uint32 address, uint32 n)
{
    return Mem_Submit(id, MEM_BLANK, address, n, NULL, NULL);
}

void Mem_MainFunction(void)
{
    if (result != MEM_JOB_PENDING) { return; }
    Efls_ResultType rc;
    switch (request.op) {
    case MEM_READ:
        rc = Efls_DrvRead(request.offset, request.target, request.length);
        break;
    case MEM_WRITE:
        rc = Efls_DrvWrite(request.offset, request.source, request.length);
        break;
    case MEM_ERASE:
        rc = Efls_DrvErase(request.offset, request.length);
        break;
    case MEM_BLANK:
        rc = Efls_DrvBlankCheck(request.offset, request.length);
        break;
    default: rc = EFLS_INVALID_ARGUMENT; break;
    }
    Mem_Finish(rc == EFLS_OK ? MEM_JOB_OK :
               (request.op == MEM_BLANK && rc == EFLS_NOT_BLANK) ? MEM_INCONSISTENT : MEM_JOB_FAILED);
}
