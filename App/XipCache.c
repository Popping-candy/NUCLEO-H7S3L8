#include "MemoryLayout.h"
#include "Std_Types.h"

#define REG(address) (*(volatile uint32 *)(uintptr_t)(address))
#define MPU_RNR REG(0xE000ED98U)
#define MPU_RBAR REG(0xE000ED9CU)
#define MPU_RASR REG(0xE000EDA0U)
#define SCB_ICIALLU REG(0xE000EF50U)
#define SCB_CCR REG(0xE000ED14U)
#define CCR_IC (1U << 17U)
#define CCR_DC (1U << 16U)
#define SLOT_ATTR ((6U << 24U) | (1U << 19U) | (22U << 1U) | 1U)

static void Barrier(void)
{
    __asm volatile ("dsb\n\tisb" ::: "memory");
}

/* Hboot1 hands off with interrupts masked, MPU region 2 read-only and both
 * caches off. Only make the executable slot cacheable. Region 3 stays XN. */
bool App_EnableXipCache(void)
{
    uint32 saved = MPU_RNR;
    MPU_RNR = 2U;
    if ((MPU_RBAR & ~31U) != BOARD_NOR_BASE + BOARD_APP_A_OFFSET ||
        MPU_RASR != SLOT_ATTR || (SCB_CCR & (CCR_IC | CCR_DC)) != 0U) {
        MPU_RNR = saved;
        return false;
    }
    Barrier();
    MPU_RASR = (SLOT_ATTR & ~(1U << 19U)) | (1U << 17U);
    MPU_RNR = saved;
    Barrier();
    SCB_ICIALLU = 0U;
    Barrier();
    SCB_CCR |= CCR_IC;
    Barrier();
    return (SCB_CCR & CCR_IC) != 0U;
}
