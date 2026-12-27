#ifndef DET_H
#define DET_H
#include "Std_Types.h"

#define DET_MODULE_ID 15U
#define DET_CAPACITY 16U
typedef enum { DET_DEVELOPMENT, DET_RUNTIME, DET_TRANSIENT } Det_Kind;
typedef struct {
    uint32 sequence;
    uint16 module;
    uint8 instance;
    uint8 api;
    uint8 error;
    Det_Kind kind;
} Det_Event;

typedef Std_ReturnType (*Det_HookType)(uint16 module, uint8 instance, uint8 api, uint8 error);
typedef struct {
    uint8 instance;
    Det_HookType development;
    Det_HookType runtime;
} Det_ConfigType;
void Det_GetVersionInfo(Std_VersionInfoType *info);
void Det_Init(const Det_ConfigType *config);
void Det_Start(void);
Std_ReturnType Det_ReportError(uint16 module, uint8 instance, uint8 api, uint8 error);
Std_ReturnType Det_ReportRuntimeError(uint16 module, uint8 instance, uint8 api, uint8 error);
Std_ReturnType Det_ReportTransientFault(uint16 module, uint8 instance, uint8 api, uint8 fault);
Std_ReturnType Det_ReadRecent(uint8 age, Det_Event *event);
uint32 Det_GetCount(void);
#endif
