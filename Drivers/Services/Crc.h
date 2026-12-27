#ifndef CRC_H
#define CRC_H
#include "Std_Types.h"
#define CRC_MODULE_ID 201U

uint8 Crc_CalculateCRC8(const uint8 *data, uint32 length, uint8 start, boolean first);
uint8 Crc_CalculateCRC8H2F(const uint8 *data, uint32 length, uint8 start, boolean first);
uint16 Crc_CalculateCRC16(const uint8 *data, uint32 length, uint16 start, boolean first);
uint16 Crc_CalculateCRC16ARC(const uint8 *data, uint32 length, uint16 start, boolean first);
uint32 Crc_CalculateCRC32(const uint8 *data, uint32 length, uint32 start, boolean first);
uint32 Crc_CalculateCRC32P4(const uint8 *data, uint32 length, uint32 start, boolean first);
uint64 Crc_CalculateCRC64(const uint8 *data, uint32 length, uint64 start, boolean first);
typedef enum { CRC_IEEE, CRC_AUTOSAR_P4 } Crc_PolynomialType;
/* Project extension. E_NOT_OK leaves the caller's result unchanged. */
Std_ReturnType Crc_CalculateHardware32(Crc_PolynomialType polynomial, const uint8 *data,
                                       uint32 length, uint32 start, boolean first, uint32 *result);
void Crc_GetVersionInfo(Std_VersionInfoType *info);
#endif
