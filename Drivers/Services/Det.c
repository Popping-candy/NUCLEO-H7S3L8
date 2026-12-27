#include "Det.h"
#include "SchM.h"

static Det_Event events[DET_CAPACITY];
static uint32 sequence;
static uint8 used;
static bool initialized;
static Det_ConfigType hooks;
static bool inHook;

void Det_Init(const Det_ConfigType *config)
{
    uint32 key = SchM_Enter();
    sequence = 0U;
    used = 0U;
    initialized = true;
    hooks = config == NULL ? (Det_ConfigType){0} : *config;
    SchM_Exit(key);
}

void Det_Start(void)
{
    /* Volatile ring is available immediately after Det_Init. */
}

static Std_ReturnType Det_Log(uint16 module, uint8 instance, uint8 api, uint8 error, Det_Kind kind)
{
    uint32 key = SchM_Enter();
    Det_HookType hook = NULL;
    if (initialized) {
        uint32 index = sequence % DET_CAPACITY;
        ++sequence;
        events[index] = (Det_Event){sequence, module, instance, api, error, kind};
        if (used < DET_CAPACITY) {
            ++used;
        }
        if (!inHook) {
            if (kind == DET_DEVELOPMENT) {
                hook = hooks.development;
            } else if (kind == DET_RUNTIME) {
                hook = hooks.runtime;
            }
            inHook = hook != NULL;
        }
    }
    SchM_Exit(key);
    if (hook != NULL) {
        (void)hook(module, instance, api, error);
        key = SchM_Enter();
        inHook = false;
        SchM_Exit(key);
    }
    return E_OK;
}

#if defined(DET_STOP_ON_ERROR)
__attribute__((noinline, noreturn)) static void Det_Halt(void)
{
    for (;;) { __asm volatile ("nop"); }
}
#endif

Std_ReturnType Det_ReportError(uint16 module, uint8 instance, uint8 api, uint8 error)
{
    (void)Det_Log(module, instance, api, error, DET_DEVELOPMENT);
#if defined(DET_STOP_ON_ERROR)
    Det_Halt();
#else
    return E_OK;
#endif
}

Std_ReturnType Det_ReportRuntimeError(uint16 module, uint8 instance, uint8 api, uint8 error)
{
    return Det_Log(module, instance, api, error, DET_RUNTIME);
}

Std_ReturnType Det_ReportTransientFault(uint16 module, uint8 instance, uint8 api, uint8 fault)
{
    return Det_Log(module, instance, api, fault, DET_TRANSIENT);
}

Std_ReturnType Det_ReadRecent(uint8 age, Det_Event *event)
{
    Std_ReturnType result = E_NOT_OK;
    uint32 key = SchM_Enter();
    if (age < used && event != NULL) {
        *event = events[(sequence - 1U - age) % DET_CAPACITY];
        result = E_OK;
    }
    SchM_Exit(key);
    return result;
}

uint32 Det_GetCount(void)
{
    uint32 key = SchM_Enter();
    uint32 count = sequence;
    SchM_Exit(key);
    return count;
}

void Det_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info == NULL) {
        (void)Det_ReportError(DET_MODULE_ID, 0U, 3U, 1U);
        return;
    }
    *info = (Std_VersionInfoType){0U, DET_MODULE_ID, 1U, 0U, 0U};
}
