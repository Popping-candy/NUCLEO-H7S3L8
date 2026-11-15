#ifndef BOOT_IMAGE_H
#define BOOT_IMAGE_H

#include "Std_Types.h"

typedef enum {
    BOOT_IMAGE_OK, BOOT_IMAGE_READ_ERROR, BOOT_IMAGE_EMPTY, BOOT_IMAGE_FORMAT,
    BOOT_IMAGE_HEADER_CRC, BOOT_IMAGE_RANGE, BOOT_IMAGE_VECTOR,
    BOOT_IMAGE_PAYLOAD_CRC, BOOT_IMAGE_MAP_MISMATCH
} BootImage_Result;

typedef struct {
    uint32 vtor;
    uint32 msp;
    uint32 reset;
    uint32 length;
    uint32 version;
} BootImage;

BootImage_Result BootImage_ValidateA(BootImage *image);
BootImage_Result BootImage_CheckMapped(const BootImage *image);

#endif
