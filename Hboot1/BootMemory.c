#include "BootMemory.h"
#include "MemoryLayout.h"
#include "Std_Types.h"

#define MPU_REG(address) (*(volatile uint32 *)(uintptr_t)(address))
#define MPU_CTRL MPU_REG(0xE000ED94U)
#define MPU_RNR  MPU_REG(0xE000ED98U)
#define MPU_RBAR MPU_REG(0xE000ED9CU)
#define MPU_RASR MPU_REG(0xE000EDA0U)
#define MPU_XN   (1U << 28U)
#define MPU_RO   (6U << 24U)
#define MPU_NORMAL_NONCACHEABLE (1U << 19U)

_Static_assert(BOARD_NOR_BASE == 0x70000000U && BOARD_NOR_SIZE == (1U << 25U),
               "Review the MPU window for this board layout");
_Static_assert(BOARD_APP_A_OFFSET == 0U && BOARD_APP_SLOT_SIZE == (1U << 23U) &&
               BOARD_IMAGE_HEADER_SIZE == (1U << 12U), "Review MPU App A regions");

static void BootMemory_SetRegion(uint32 number, uint32 start, uint32 sizeLog2, uint32 attr)
{
    MPU_RNR = number;
    MPU_RBAR = start;
    MPU_RASR = attr | ((sizeLog2 - 1U) << 1U) | 1U;
}

static void BootMemory_Barrier(void)
{
    __asm volatile ("dsb\n\tisb" ::: "memory");
}

void BootMemory_BlockWindow(void)
{
    /* 启动时 I/D Cache 均关闭。映射建立前禁止整个 XSPI2 窗口访问。 */
    BootMemory_SetRegion(0U, BOARD_NOR_BASE, 28U, MPU_XN);
    MPU_CTRL = 5U; /* ENABLE + PRIVDEFENA，保留其他地址的特权默认映射。 */
    BootMemory_Barrier();
}

void BootMemory_AllowAppA(void)
{
    const uint32 readOnly = MPU_RO | MPU_NORMAL_NONCACHEABLE;
    /* 区域号越大，覆盖优先级越高。先开放有效容量，再精确覆盖可执行槽和不可执行头。 */
    BootMemory_SetRegion(1U, BOARD_NOR_BASE, 25U, readOnly | MPU_XN);
    BootMemory_SetRegion(3U, BOARD_NOR_BASE + BOARD_APP_A_OFFSET, 12U, readOnly | MPU_XN);
    BootMemory_SetRegion(2U, BOARD_NOR_BASE + BOARD_APP_A_OFFSET, 23U, readOnly);
    BootMemory_Barrier();
}
