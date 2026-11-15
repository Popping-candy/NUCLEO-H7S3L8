#ifndef FLS_REG_H
#define FLS_REG_H

/* Macronix MX25UW25645G，单线 STR、无全局 4 字节地址模式切换。 */
#define FLS_CMD_ID         0x9FU
#define FLS_CMD_SFDP       0x5AU
#define FLS_CMD_READ4      0x13U
#define FLS_CMD_PROGRAM4   0x12U
#define FLS_CMD_SECTOR4    0x21U
#define FLS_CMD_RDSR       0x05U
#define FLS_CMD_RDSCUR     0x2BU
#define FLS_CMD_WREN       0x06U
#define FLS_CMD_OPI_RESET_EN 0x6699U
#define FLS_CMD_OPI_RESET  0x9966U
#define FLS_SR_WIP         (1U << 0U)
#define FLS_SR_WEL         (1U << 1U)
#define FLS_SECURITY_FAILURE ((1U << 5U) | (1U << 6U))

#endif
