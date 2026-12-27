#ifndef STD_TYPES_H
#define STD_TYPES_H

#include <stddef.h>
#include "Platform_Types.h"

typedef uint8 Std_ReturnType;
#define E_OK 0U
#define E_NOT_OK 1U
#define STD_ACTIVE 1U
#define STD_IDLE 0U
#define STD_AR_RELEASE_MAJOR_VERSION 4U
#define STD_AR_RELEASE_MINOR_VERSION 9U
#define STD_AR_RELEASE_REVISION_VERSION 0U

#define STD_LOW  0x00U
#define STD_HIGH 0x01U
#define STD_OFF  0x00U
#define STD_ON   0x01U

typedef struct {
    uint16 vendorID;
    uint16 moduleID;
    uint8 sw_major_version;
    uint8 sw_minor_version;
    uint8 sw_patch_version;
} Std_VersionInfoType;

#endif
