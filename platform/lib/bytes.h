/* bytes.h - numbers in a message, high byte first (big-endian), as our CAN messages have them.
 * Author: Mahad Faisal* (2026) */
#ifndef PLATFORM_LIB_BYTES_H
#define PLATFORM_LIB_BYTES_H

#include <stdint.h>

#define BYTES_INLINE static inline __attribute__((always_inline))

BYTES_INLINE void put_be16(uint8_t *to, uint16_t value)
{
    to[0] = (uint8_t)(value >> 8);
    to[1] = (uint8_t)value;
}

/* The lowest 24 bits of value. */
BYTES_INLINE void put_be24(uint8_t *to, uint32_t value)
{
    to[0] = (uint8_t)(value >> 16);
    to[1] = (uint8_t)(value >> 8);
    to[2] = (uint8_t)value;
}

BYTES_INLINE void put_be32(uint8_t *to, uint32_t value)
{
    to[0] = (uint8_t)(value >> 24);
    to[1] = (uint8_t)(value >> 16);
    to[2] = (uint8_t)(value >> 8);
    to[3] = (uint8_t)value;
}

BYTES_INLINE uint16_t get_be16(const uint8_t *from)
{
    return (uint16_t)(((uint16_t)from[0] << 8) | from[1]);
}

BYTES_INLINE uint32_t get_be32(const uint8_t *from)
{
    return ((uint32_t)from[0] << 24) | ((uint32_t)from[1] << 16) |
           ((uint32_t)from[2] << 8) | (uint32_t)from[3];
}

#endif
