#include "Crc.h"

static uint32 Crc_Forward(const uint8 *data, uint32 length, uint32 crc, uint32 poly, uint8 width)
{
    const uint32 top = 1UL << (width - 1U);
    while (length-- != 0U) {
        crc ^= (uint32)*data++ << (width - 8U);
        for (uint8 bit = 0U; bit < 8U; ++bit) {
            crc = (crc << 1U) ^ ((crc & top) != 0U ? poly : 0U);
        }
    }
    return crc;
}

static uint32 Crc_Reflected(const uint8 *data, uint32 length, uint32 crc, uint32 poly)
{
    while (length-- != 0U) {
        crc ^= *data++;
        for (uint8 bit = 0U; bit < 8U; ++bit) {
            crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? poly : 0U);
        }
    }
    return crc;
}

uint8 Crc_CalculateCRC8(const uint8 *data, uint32 length, uint8 start, boolean first)
{
    return (uint8)~Crc_Forward(data, length, first ? 255U : start ^ 255U, 0x1DU, 8U);
}

uint8 Crc_CalculateCRC8H2F(const uint8 *data, uint32 length, uint8 start, boolean first)
{
    return (uint8)~Crc_Forward(data, length, first ? 255U : start ^ 255U, 0x2FU, 8U);
}

uint16 Crc_CalculateCRC16(const uint8 *data, uint32 length, uint16 start, boolean first)
{
    return (uint16)Crc_Forward(data, length, first ? 65535U : start, 0x1021U, 16U);
}

uint16 Crc_CalculateCRC16ARC(const uint8 *data, uint32 length, uint16 start, boolean first)
{
    return (uint16)Crc_Reflected(data, length, first ? 0U : start, 0xA001U);
}

uint32 Crc_CalculateCRC32(const uint8 *data, uint32 length, uint32 start, boolean first)
{
    return ~Crc_Reflected(data, length, first ? UINT32_MAX : ~start, 0xEDB88320U);
}

uint32 Crc_CalculateCRC32P4(const uint8 *data, uint32 length, uint32 start, boolean first)
{
    return ~Crc_Reflected(data, length, first ? UINT32_MAX : ~start, 0xC8DF352FU);
}

uint64 Crc_CalculateCRC64(const uint8 *data, uint32 length, uint64 start, boolean first)
{
    uint64 crc = first ? UINT64_MAX : ~start;
    while (length-- != 0U) {
        crc ^= *data++;
        for (uint8 bit = 0U; bit < 8U; ++bit) {
            crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? UINT64_C(0xC96C5795D7870F42) : 0U);
        }
    }
    return ~crc;
}

void Crc_GetVersionInfo(Std_VersionInfoType *info)
{
    if (info != NULL) {
        *info = (Std_VersionInfoType){0U, CRC_MODULE_ID, 1U, 0U, 0U};
    }
}
