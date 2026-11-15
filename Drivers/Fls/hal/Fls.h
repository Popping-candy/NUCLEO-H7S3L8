#ifndef FLS_H
#define FLS_H

#include "Std_Types.h"
#include "MemoryLayout.h"

#define FLS_SIZE BOARD_NOR_SIZE
#define FLS_PAGE_SIZE 256U
#define FLS_SECTOR_SIZE 4096U

typedef enum {
    FLS_OK, FLS_INVALID, FLS_NOT_READY, FLS_IO_ERROR, FLS_TIMEOUT,
    FLS_WRONG_DEVICE, FLS_WRITE_DISABLED, FLS_DEVICE_ERROR
} Fls_ResultType;

/* 偏移以 NOR 物理起点为零。调用方串行化访问，保持 XSPI2 内核时钟稳定。 */
Fls_ResultType Fls_Init(void);
Fls_ResultType Fls_ReadId(uint8 id[3]);
Fls_ResultType Fls_ReadSfdp(uint32 offset, uint8 *data, uint32 length);
Fls_ResultType Fls_Read(uint32 offset, uint8 *data, uint32 length);
/* 只做 1→0 编程，自动分页。成功后的内容校验由调用方读取完成。 */
Fls_ResultType Fls_Write(uint32 offset, const uint8 *data, uint32 length);
/* 起点与长度都按 4 KiB 对齐。 */
Fls_ResultType Fls_Erase(uint32 offset, uint32 length);

/* 建立 CPU 只读映射，后续间接接口停止服务直到 MCU 复位。 */
Fls_ResultType Fls_EnableMappedRead(void);

#endif
