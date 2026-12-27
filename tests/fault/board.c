#include "Cdd_Fault.h"
#include "Mcu.h"
#include "Fault_Frame.h"
#include "Crc.h"

volatile uint32 testStart;
volatile uint32 passed, negatives;
Cdd_FaultContext snapshot;
extern const uint16 faultInstruction;

__attribute__((noinline, noreturn)) void Test_Done(void)
{
    for (;;) { __asm volatile ("nop"); }
}

__attribute__((noreturn)) void Cdd_Fault_Stop(void)
{
    /* Only the fault test requests a reset instead of stopping. */
    Mcu_PerformReset();
    Test_Done();
}

static bool NegativeTests(void)
{
    /* This image owns the 60-byte retained slot. Damage only its temporary record. */
    volatile uint32 *record = (volatile uint32 *)0x20000000U;
    const uint32 tag = record[0], crc = record[14];
    Cdd_FaultContext output = {.version = UINT32_MAX};
    record[0] ^= 1U;
    if (Cdd_Fault_Read(&output) != E_NOT_OK) { return false; }
    ++negatives;
    record[0] = tag;
    record[14] ^= 1U;
    if (Cdd_Fault_Read(&output) != E_NOT_OK) { return false; }
    ++negatives;
    Cdd_FaultContext other = snapshot;
    other.version = 2U;
    record[1] = other.version;
    record[14] = Crc_CalculateCRC32P4((const uint8 *)&other, sizeof other, 0U, TRUE);
    if (Cdd_Fault_Read(&output) != E_NOT_OK || output.version != UINT32_MAX) { return false; }
    ++negatives;
    record[1] = 1U;
    record[14] = crc;
    if (Cdd_Fault_Read(&output) != E_OK || output.pc != snapshot.pc) { return false; }
    static const uint32 invalid[][3] = {
        {BOARD_APP_STACK_START - 4U, 0xFFFFFFF9U, 0U},
        {BOARD_APP_STACK_START + 1U, 0xFFFFFFF9U, 0U},
        {BOARD_APP_STACK_TOP - 28U, 0xFFFFFFF9U, 0U},
        {BOARD_APP_STACK_TOP - 32U, 0xFFFFFFE9U, 0U},
        {0xFFFFFFFCU, 0xFFFFFFF1U, 0U},
        {BOARD_APP_STACK_START, 0xFFFFFFFDU, 0U},
        {BOARD_APP_STACK_START, 0U, 0U},
        {BOARD_APP_STACK_START, 0xFFFFFFF9U, 1U << 4U},
        {BOARD_APP_STACK_START, 0xFFFFFFF9U, 1U << 13U}
    };
    for (uint32 i = 0U; i < sizeof invalid / sizeof invalid[0]; ++i) {
        if (Fault_FrameReadable(invalid[i][0], invalid[i][1], invalid[i][2])) { return false; }
        ++negatives;
    }
    return Fault_FrameReadable(BOARD_APP_STACK_TOP - 104U, 0xFFFFFFE1U, 0U) &&
           Fault_FrameReadable(BOARD_APP_STACK_TOP - 32U, 0xFFFFFFF9U, 0U);
}

int main(void)
{
    Mcu_Init(&Mcu_Config);
    if (Cdd_Fault_Read(&snapshot) == E_OK && snapshot.vectorBase == 0x08000000U &&
        snapshot.pc == (uint32)&faultInstruction && snapshot.frameValid == 1U &&
        snapshot.exception == 3U && (snapshot.cfsr & (1U << 16U)) != 0U &&
        (snapshot.hfsr & (1U << 30U)) != 0U) {
        bool ok = NegativeTests();
        Cdd_Fault_Clear();
        if (ok && Cdd_Fault_Read(&snapshot) == E_NOT_OK) { passed = 1U; }
        Test_Done();
    }
    while (testStart == 0U) {}
    Cdd_Fault_Clear();
    __asm volatile (".global faultInstruction\nfaultInstruction:\nudf #1" ::: "memory");
    Test_Done();
}
