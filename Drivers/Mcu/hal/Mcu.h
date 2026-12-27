#ifndef MCU_H
#define MCU_H

#include <stdbool.h>
#include "Std_Types.h"

typedef enum {
    MCU_CLOCK_HSI,
    MCU_CLOCK_PLL1_192MHZ,
    MCU_CLOCK_PLL1_600MHZ
} Mcu_ClockType;

typedef enum {
    MCU_SOURCE_HSI,
    MCU_SOURCE_CSI,
    MCU_SOURCE_HSE,
    MCU_SOURCE_PLL1,
    MCU_SOURCE_UNKNOWN
} Mcu_ClockSourceType;

typedef enum {
    MCU_PLL_LOCKED,
    MCU_PLL_UNLOCKED,
    MCU_PLL_STATUS_UNDEFINED
} Mcu_PllStatusType;

typedef enum {
    MCU_CLOCK_OK,
    MCU_CLOCK_NOT_INITIALIZED,
    MCU_CLOCK_INVALID_PROFILE,
    MCU_CLOCK_HSI_TIMEOUT,
    MCU_CLOCK_HSI_SWITCH_TIMEOUT,
    MCU_CLOCK_SUPPLY_NOT_READY,
    MCU_CLOCK_VOS_TIMEOUT,
    MCU_CLOCK_HSE_STOP_TIMEOUT,
    MCU_CLOCK_HSE_TIMEOUT,
    MCU_CLOCK_PLL_SOURCE_IN_USE,
    MCU_CLOCK_PLL_STOP_TIMEOUT,
    MCU_CLOCK_PLL_LOCK_TIMEOUT,
    MCU_CLOCK_PLL_NOT_PREPARED,
    MCU_CLOCK_FLASH_TIMING_FAILED,
    MCU_CLOCK_PLL_SWITCH_TIMEOUT,
    MCU_CLOCK_SRAM_ECC_ENABLED  /* 600 MHz 档要求 SRAM ECC 关闭。 */
} Mcu_ClockResultType;

typedef struct {
    Mcu_ClockSourceType source;
    uint32 sysHz;   /* SYSCLK 多路选择器输出，未经过 CPU 分频。 */
    uint32 coreHz;
    uint32 ahbHz;
    uint32 apb1Hz;
    uint32 apb2Hz;
    uint32 apb4Hz;
    uint32 apb5Hz;
} Mcu_ClockInfoType;

/* 启动阶段串行调用。先 Mcu_Init，再选时钟方案，PLL 档最后执行分配。 */
#define MCU_MODULE_ID 101U
#define MCU_RAW_RESET_UNDEFINED UINT32_MAX
#define MCU_PLL_POLL_LIMIT 1000000U
typedef uint32 Mcu_RawResetType;
typedef enum {
    MCU_POWER_ON_RESET, MCU_WATCHDOG_RESET, MCU_SW_RESET, MCU_RESET_UNDEFINED,
    MCU_EXTERNAL_RESET, MCU_BROWN_OUT_RESET
} Mcu_ResetType;
Mcu_ResetType Mcu_GetResetReason(void);
void Mcu_PerformReset(void);
typedef enum { MCU_MODE_RUN, MCU_MODE_SLEEP } Mcu_ModeType;
/* Privileged thread, PRIMASK=1, BASEPRI=FAULTMASK=0. Arm a wake IRQ first. */
void Mcu_SetMode(Mcu_ModeType mode);
#define MCU_RAM_SECTIONS 2U
#define MCU_RAM_WORDS 64U
#define McuConf_McuRamSection_Transfer 0U
#define McuConf_McuRamSection_Scratch 1U
typedef uint8 Mcu_RamSectionType;
typedef struct {
    uint32 clockMask;
    uint8 ramDefault[MCU_RAM_SECTIONS];
} Mcu_ConfigType;
/* Application-owned AXI SRAM. Startup clears both. No caller-supplied addresses. */
extern volatile uint32 Mcu_Ram[MCU_RAM_SECTIONS][MCU_RAM_WORDS];
Std_ReturnType Mcu_InitRamSection(Mcu_RamSectionType section);
extern const Mcu_ConfigType Mcu_Config;
void Mcu_Init(const Mcu_ConfigType *config);
void Mcu_GetVersionInfo(Std_VersionInfoType *info);
uint32 Mcu_GetTimerClockHz(void);
Std_ReturnType Mcu_InitClock(Mcu_ClockType profile);
/* 启动扩展。pollLimit 是 PLL 锁定状态的最大读取次数，传 0 可验证超时回退。 */
Std_ReturnType Mcu_ApplyClock(Mcu_ClockType profile, uint32 pollLimit);
Mcu_PllStatusType Mcu_GetPllStatus(void);
Std_ReturnType Mcu_DistributePllClock(void);

/* 按当前寄存器配置计算标称频率，单位 Hz。 */
Mcu_ClockInfoType Mcu_GetClockInfo(void);
/* RCC_RSR 的原始标志位，可以同时有多个置位。 */
Mcu_RawResetType Mcu_GetResetRawValue(void);
/* 保留原始失败阶段，另行报告 HSI 回退是否完成。 */
Mcu_ClockResultType Mcu_GetLastClockError(void);
Mcu_ClockResultType Mcu_GetFallbackResult(void);

/* CMSIS 约定的 CPU 时钟快照，时钟切换后由驱动更新。 */
extern uint32 SystemCoreClock;

/* 启动阶段使能 USART3 门控并选择 PCLK1。共享选择器无法切换时返回 false。 */
bool Mcu_EnableUsart3Clock(void);
/* 返回 USART3 内核时钟的标称频率。门控关闭或来源不受支持时返回 0 Hz。 */
uint32 Mcu_GetUsart3ClockHz(void);

/* 启动阶段专用。使能 Port 2 电源域并把 XSPI2 内核时钟设置为 HCLK。 */
bool Mcu_EnableXspi2Clock(void);
uint32 Mcu_GetXspi2ClockHz(void);

#endif
