#ifndef XSPI_H
#define XSPI_H

#include <stdbool.h>
#include "Std_Types.h"

typedef enum {
    XSPI_OK, XSPI_INVALID, XSPI_TIMEOUT, XSPI_TRANSFER_ERROR
} Xspi_ResultType;

typedef struct {
    uint16 opcode;
    uint8 addressBytes; /* 0、3 或 4。 */
    uint8 dummyCycles;
    uint32 address;
    bool octalDtrInstruction; /* 仅用于恢复设备的协议复位命令。 */
} Xspi_CommandType;

/* NUCLEO 板级配置使用的 XSPI2。所有命令串行、阻塞执行。 */
Xspi_ResultType Xspi_Init(uint32 limitHz);
Xspi_ResultType Xspi_Command(const Xspi_CommandType *command);
Xspi_ResultType Xspi_Read(const Xspi_CommandType *command, uint8 *data, uint32 size);
Xspi_ResultType Xspi_Write(const Xspi_CommandType *command, const uint8 *data, uint32 size);

/* 单线 32 位地址只读映射，保持到 MCU 复位。 */
Xspi_ResultType Xspi_EnableMappedRead(uint8 opcode);

#endif
