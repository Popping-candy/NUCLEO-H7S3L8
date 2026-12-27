#ifndef CDD_NOR_H
#define CDD_NOR_H

#include "Std_Types.h"
#include "MemoryLayout.h"

#define CDD_NOR_SIZE BOARD_NOR_SIZE
#define CDD_NOR_PAGE_SIZE 256U
#define CDD_NOR_SECTOR_SIZE 4096U

typedef enum {
    CDD_NOR_OK, CDD_NOR_INVALID, CDD_NOR_NOT_READY, CDD_NOR_IO_ERROR, CDD_NOR_TIMEOUT,
    CDD_NOR_WRONG_DEVICE, CDD_NOR_WRITE_DISABLED, CDD_NOR_DEVICE_ERROR
} Cdd_Nor_ResultType;

/* 偏移以 NOR 物理起点为零。调用方串行化访问，保持 XSPI2 内核时钟稳定。 */
Cdd_Nor_ResultType Cdd_Nor_Init(void);
Cdd_Nor_ResultType Cdd_Nor_ReadId(uint8 id[3]);
Cdd_Nor_ResultType Cdd_Nor_ReadSfdp(uint32 offset, uint8 *data, uint32 length);
Cdd_Nor_ResultType Cdd_Nor_Read(uint32 offset, uint8 *data, uint32 length);
/* 只做 1→0 编程，自动分页。成功后的内容校验由调用方读取完成。 */
Cdd_Nor_ResultType Cdd_Nor_Write(uint32 offset, const uint8 *data, uint32 length);
/* 起点与长度都按 4 KiB 对齐。 */
Cdd_Nor_ResultType Cdd_Nor_Erase(uint32 offset, uint32 length);

/* 建立 CPU 只读映射，后续间接接口停止服务直到 MCU 复位。 */
Cdd_Nor_ResultType Cdd_Nor_EnableMappedRead(void);

#endif
