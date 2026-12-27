#ifndef FLS_H
#define FLS_H
#include "Std_Types.h"
#include "MemIf_Types.h"
#include "SchM_Fls.h"

#define FLS_MODULE_ID 92U
#define FLS_TOTAL_SIZE 8192U
#define FLS_PAGE_SIZE 16U
#define FLS_READ_NORMAL 128U
#define FLS_READ_FAST 512U
#define FLS_WRITE_NORMAL 16U
#define FLS_WRITE_FAST 64U
typedef uint32 Fls_AddressType;
typedef uint32 Fls_LengthType;
typedef struct {
    void (*jobEnd)(void);
    void (*jobError)(void);
} Fls_ConfigType;

/* One foreground owner. Keep buffers valid until the job leaves PENDING. */
void Fls_Init(const Fls_ConfigType *config);
Std_ReturnType Fls_Erase(Fls_AddressType address, Fls_LengthType length);
Std_ReturnType Fls_Write(Fls_AddressType address, const uint8 *source, Fls_LengthType length);
Std_ReturnType Fls_Read(Fls_AddressType address, uint8 *target, Fls_LengthType length);
Std_ReturnType Fls_Compare(Fls_AddressType address, const uint8 *source, Fls_LengthType length);
Std_ReturnType Fls_BlankCheck(Fls_AddressType address, Fls_LengthType length);
void Fls_Cancel(void);
void Fls_SetMode(MemIf_ModeType mode);
MemIf_StatusType Fls_GetStatus(void);
MemIf_JobResultType Fls_GetJobResult(void);
void Fls_GetVersionInfo(Std_VersionInfoType *info);
#endif
