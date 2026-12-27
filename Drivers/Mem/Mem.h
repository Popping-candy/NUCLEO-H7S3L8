#ifndef MEM_H
#define MEM_H
#include "MemAcc_GeneralTypes.h"

#define MEM_MODULE_ID 91U
#define MEM_INSTANCE 0U
#define MEM_DATA_BASE 0x0800E000U
#define MEM_SECTOR_BYTES 8192U
#define MEM_PAGE_BYTES 16U
#define MEM_READ_BYTES 128U
typedef uint32 Mem_InstanceIdType;
typedef MemAcc_AddressType Mem_AddressType;
typedef uint32 Mem_LengthType;
typedef uint8 Mem_DataType;
typedef uint32 Mem_HwServiceIdType;
typedef struct { uint8 reserved; } Mem_ConfigType;

/* Preconfigured physical driver. Pass NULL to Mem_Init. */
void Mem_Init(const Mem_ConfigType *config);
void Mem_DeInit(void);
void Mem_GetVersionInfo(Std_VersionInfoType *info);
MemAcc_MemJobResultType Mem_GetJobResult(Mem_InstanceIdType instance);
Std_ReturnType Mem_Read(Mem_InstanceIdType instance, Mem_AddressType source,
                        Mem_DataType *target, Mem_LengthType length);
Std_ReturnType Mem_Write(Mem_InstanceIdType instance, Mem_AddressType address,
                         const Mem_DataType *source, Mem_LengthType length);
Std_ReturnType Mem_BlankCheck(Mem_InstanceIdType instance, Mem_AddressType address, Mem_LengthType length);
Std_ReturnType Mem_Erase(Mem_InstanceIdType instance, Mem_AddressType address, Mem_LengthType length);
Std_ReturnType Mem_Suspend(Mem_InstanceIdType instance);
Std_ReturnType Mem_Resume(Mem_InstanceIdType instance);
void Mem_PropagateError(Mem_InstanceIdType instance);
Std_ReturnType Mem_HwSpecificService(Mem_InstanceIdType instance, Mem_HwServiceIdType service,
                                     Mem_DataType *data, Mem_LengthType *length);
#endif
