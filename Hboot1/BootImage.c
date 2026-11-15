#include <stdbool.h>
#include "BootImage.h"
#include "Fls.h"
#include "ImageFormat.h"

#define APP_VECTOR_BASE (BOARD_NOR_BASE + BOARD_APP_A_OFFSET + BOARD_IMAGE_HEADER_SIZE)
#define APP_PAYLOAD_OFFSET (BOARD_APP_A_OFFSET + BOARD_IMAGE_HEADER_SIZE)
#define APP_PAYLOAD_LIMIT (BOARD_APP_SLOT_SIZE - BOARD_IMAGE_HEADER_SIZE)
#define CRC_CHUNK 256U

static uint32 BootImage_ReadLE32(const uint8 *data)
{
    return (uint32)data[0] | ((uint32)data[1] << 8U) |
           ((uint32)data[2] << 16U) | ((uint32)data[3] << 24U);
}

/* CRC-32/ISO-HDLC，init 和 xorout 都是全 1。 */
static uint32 BootImage_Crc(uint32 crc, const uint8 *data, uint32 length)
{
    while (length-- != 0U) {
        crc ^= *data++;
        for (uint8 bit = 0U; bit < 8U; ++bit) {
            const uint32 reflected = (crc & 1U) != 0U ? 0xEDB88320U : 0U;
            crc = (crc >> 1U) ^ reflected;
        }
    }
    return crc;
}

static bool BootImage_ValidVector(uint32 msp, uint32 reset, uint32 length)
{
    const uint32 pc = reset & ~1U;
    return msp > BOARD_APP_STACK_START && msp <= BOARD_APP_STACK_TOP &&
           (msp & 7U) == 0U && (reset & 1U) != 0U &&
           pc >= APP_VECTOR_BASE + IMAGE_VECTOR_BYTES && pc <= APP_VECTOR_BASE + length - 2U;
}

/* 先验证范围与向量，再按固定缓冲区大小流式读回整个载荷。 */
BootImage_Result BootImage_ValidateA(BootImage *image)
{
    uint8 header[IMAGE_HEADER_BYTES];
    if (Fls_Read(BOARD_APP_A_OFFSET, header, sizeof header) != FLS_OK) {
        return BOOT_IMAGE_READ_ERROR;
    }

    const uint32 magic = BootImage_ReadLE32(header + IMAGE_MAGIC_OFFSET);
    if (magic == UINT32_MAX) {
        return BOOT_IMAGE_EMPTY;
    }
    if (magic != IMAGE_MAGIC ||
        BootImage_ReadLE32(header + IMAGE_FORMAT_VERSION_OFFSET) != IMAGE_FORMAT_VERSION ||
        BootImage_ReadLE32(header + IMAGE_BOARD_OFFSET) != IMAGE_BOARD ||
        BootImage_ReadLE32(header + IMAGE_SLOT_OFFSET) != IMAGE_SLOT_A ||
        BootImage_ReadLE32(header + IMAGE_BOOT_ABI_OFFSET) != IMAGE_BOOT_ABI) {
        return BOOT_IMAGE_FORMAT;
    }
    if (~BootImage_Crc(UINT32_MAX, header, IMAGE_HEADER_CRC_OFFSET) !=
        BootImage_ReadLE32(header + IMAGE_HEADER_CRC_OFFSET)) {
        return BOOT_IMAGE_HEADER_CRC;
    }

    const uint32 length = BootImage_ReadLE32(header + IMAGE_LENGTH_OFFSET);
    if (length < IMAGE_VECTOR_BYTES + 2U || length > APP_PAYLOAD_LIMIT ||
        BootImage_ReadLE32(header + IMAGE_VECTOR_OFFSET) != BOARD_IMAGE_HEADER_SIZE) {
        return BOOT_IMAGE_RANGE;
    }

    uint8 block[CRC_CHUNK];
    if (Fls_Read(APP_PAYLOAD_OFFSET, block, 8U) != FLS_OK) {
        return BOOT_IMAGE_READ_ERROR;
    }
    const uint32 msp = BootImage_ReadLE32(block);
    const uint32 reset = BootImage_ReadLE32(block + 4U);
    if (!BootImage_ValidVector(msp, reset, length)) {
        return BOOT_IMAGE_VECTOR;
    }

    uint32 crc = UINT32_MAX;
    for (uint32 pos = 0U; pos < length;) {
        const uint32 left = length - pos;
        const uint32 count = left < sizeof block ? left : sizeof block;
        if (Fls_Read(APP_PAYLOAD_OFFSET + pos, block, count) != FLS_OK) {
            return BOOT_IMAGE_READ_ERROR;
        }
        crc = BootImage_Crc(crc, block, count);
        pos += count;
    }
    if (~crc != BootImage_ReadLE32(header + IMAGE_PAYLOAD_CRC_OFFSET)) {
        return BOOT_IMAGE_PAYLOAD_CRC;
    }

    *image = (BootImage) {
        .vtor = APP_VECTOR_BASE, .msp = msp, .reset = reset, .length = length,
        .version = BootImage_ReadLE32(header + IMAGE_APP_VERSION_OFFSET)
    };
    return BOOT_IMAGE_OK;
}

BootImage_Result BootImage_CheckMapped(const BootImage *image)
{
    const volatile uint32 *const vectors = (const volatile uint32 *)(uintptr_t)image->vtor;
    return vectors[0] == image->msp && vectors[1] == image->reset ?
           BOOT_IMAGE_OK : BOOT_IMAGE_MAP_MISMATCH;
}
