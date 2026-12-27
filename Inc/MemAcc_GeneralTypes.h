#ifndef MEMACC_GENERAL_TYPES_H
#define MEMACC_GENERAL_TYPES_H
#include "Std_Types.h"

/* Types shared by physical memory drivers in the 32-bit board profile. */
typedef uint32 MemAcc_AddressType;
typedef enum {
    MEM_JOB_OK = 0, MEM_JOB_PENDING = 1, MEM_JOB_FAILED = 2, MEM_INCONSISTENT = 3,
    MEM_ECC_UNCORRECTED = 4, MEM_ECC_CORRECTED = 5
} MemAcc_MemJobResultType;

#define E_MEM_SERVICE_NOT_AVAIL ((Std_ReturnType)2U)
#endif
