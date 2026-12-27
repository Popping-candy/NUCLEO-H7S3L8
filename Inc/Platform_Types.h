#ifndef PLATFORM_TYPES_H
#define PLATFORM_TYPES_H

#include <stdint.h>
#include <stdbool.h>

#define CPU_TYPE_32 32U
#define CPU_TYPE CPU_TYPE_32
#define MSB_FIRST 0U
#define LSB_FIRST 1U
#define HIGH_BYTE_FIRST 0U
#define LOW_BYTE_FIRST 1U
#define CPU_BIT_ORDER LSB_FIRST
#define CPU_BYTE_ORDER LOW_BYTE_FIRST
typedef uint8_t boolean;
typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint64_t uint64;
typedef int8_t sint8;
typedef int16_t sint16;
typedef int32_t sint32;
typedef int64_t sint64;
typedef uint32 uint8_least;
typedef uint32 uint16_least;
typedef uint32 uint32_least;
typedef sint32 sint8_least;
typedef sint32 sint16_least;
typedef sint32 sint32_least;
typedef float float32;
typedef double float64;
#define TRUE ((boolean)1U)
#define FALSE ((boolean)0U)
#endif
