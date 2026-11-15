#ifndef XSPI_REG_H
#define XSPI_REG_H

#include "Std_Types.h"

/* RM0477 XSPI2。DR 用字节访问，保持 FIFO 中字节顺序。 */
#define XSPI2_REG(offset) (*(volatile uint32 *)(uintptr_t)(0x5200A000U + (offset)))
#define XSPI2_CR   XSPI2_REG(0x00U)
#define XSPI2_DCR1 XSPI2_REG(0x08U)
#define XSPI2_DCR2 XSPI2_REG(0x0CU)
#define XSPI2_SR   XSPI2_REG(0x20U)
#define XSPI2_FCR  XSPI2_REG(0x24U)
#define XSPI2_DLR  XSPI2_REG(0x40U)
#define XSPI2_AR   XSPI2_REG(0x48U)
#define XSPI2_DR   (*(volatile uint8 *)(uintptr_t)0x5200A050U)
#define XSPI2_CCR  XSPI2_REG(0x100U)
#define XSPI2_TCR  XSPI2_REG(0x108U)
#define XSPI2_IR   XSPI2_REG(0x110U)
#define XSPI2_WCCR XSPI2_REG(0x180U)

#define XSPIM_CR (*(volatile uint32 *)(uintptr_t)0x5200B400U)
#define XSPIM_NCS_OVERRIDE (1U << 4U)

#define XSPI_ENABLE      (1U << 0U)
#define XSPI_ABORT       (1U << 1U)
#define XSPI_FMODE_SHIFT 28U
#define XSPI_FMODE_MASK  (3U << XSPI_FMODE_SHIFT)
#define XSPI_INDIRECT_READ (1U << XSPI_FMODE_SHIFT)
#define XSPI_MEMORY_MAPPED (3U << XSPI_FMODE_SHIFT)

#define XSPI_BUSY        (1U << 5U)
#define XSPI_FIFO_LEVEL  (0x7FU << 8U)
#define XSPI_FIFO_READY  (1U << 2U)
#define XSPI_COMPLETE    (1U << 1U)
#define XSPI_ERROR       (1U << 0U)
#define XSPI_CLEAR_FLAGS 0x1BU

#define XSPI_MACRONIX    (1U << 24U)
#define XSPI_DSIZE_SHIFT 16U
#define XSPI_CSHT_SHIFT  8U

#define XSPI_I_SINGLE 1U
#define XSPI_I_OCTAL_DTR_16 (4U | (1U << 3U) | (1U << 4U))
#define XSPI_A_SINGLE (1U << 8U)
#define XSPI_A_24     (2U << 12U)
#define XSPI_A_32     (3U << 12U)
#define XSPI_D_SINGLE (1U << 24U)

#endif
