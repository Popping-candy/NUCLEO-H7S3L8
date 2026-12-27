#include "Cdd_Fault.h"
#include "Crc.h"
#include "Mcu_Reg.h"
#include "SchM.h"
#include "Fault_Frame.h"

#define FAULT_TAG 0x464C5431U
#define CDD_FAULT_START_SEC_VAR_NO_INIT_32
#include "MemMap.h"
static volatile struct {
    uint32 tag;
    Cdd_FaultContext context;
    uint32 crc;
} retained MCAL_SECTION;
#define CDD_FAULT_STOP_SEC_VAR_NO_INIT_32
#include "MemMap.h"

_Static_assert(sizeof retained == 60U, "Review the retained fault ABI");

static uint32 Fault_Checksum(const Cdd_FaultContext *context)
{
    return Crc_CalculateCRC32P4((const uint8 *)context, sizeof *context, 0U, TRUE);
}

Std_ReturnType Cdd_Fault_Read(Cdd_FaultContext *context)
{
    if (context == NULL) { return E_NOT_OK; }
    uint32 key = SchM_Enter();
    if (retained.tag != FAULT_TAG) {
        SchM_Exit(key);
        return E_NOT_OK;
    }
    Cdd_FaultContext copy = retained.context;
    uint32 crc = retained.crc;
    SchM_Exit(key);
    if (copy.version != 1U || crc != Fault_Checksum(&copy)) { return E_NOT_OK; }
    *context = copy;
    return E_OK;
}

void Cdd_Fault_Clear(void)
{
    retained.tag = 0U;
    __asm volatile ("dsb" ::: "memory");
}

/* The fault test overrides this endpoint to request a system reset. */
__attribute__((weak, noreturn)) void Cdd_Fault_Stop(void)
{
    for (;;) { __asm volatile ("nop"); }
}

__attribute__((noreturn)) void Cdd_Fault_Save(uint32 sp, uint32 excReturn, uint32 exception)
{
    Cdd_Fault_Clear();
    Cdd_FaultContext ctx = {
        .version = 1U, .exception = exception, .exceptionReturn = excReturn,
        .vectorBase = MCU_SCB_VTOR, .stackPointer = sp,
        .cfsr = MCU_REG32(0xE000ED28U), .hfsr = MCU_REG32(0xE000ED2CU),
        .mmfar = MCU_REG32(0xE000ED34U), .bfar = MCU_REG32(0xE000ED38U)
    };
    /* Only dereference the board's known main stack, after a successful stack push. */
    if (Fault_FrameReadable(sp, excReturn, ctx.cfsr)) {
        const volatile uint32 *frame = (const volatile uint32 *)sp;
        ctx.lr = frame[5];
        ctx.pc = frame[6];
        ctx.xpsr = frame[7];
        ctx.frameValid = 1U;
    }
    retained.context = ctx;
    retained.crc = Fault_Checksum(&ctx);
    __asm volatile ("dmb" ::: "memory");
    retained.tag = FAULT_TAG;
    __asm volatile ("dsb" ::: "memory");
    Cdd_Fault_Stop();
}
