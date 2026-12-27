/* crc.c - see crc.h. Author: Mahad Faisal* (2026) */
#include "platform/lib/crc.h"

#include <string.h>

/* Table for four bits at a time: 64 bytes, and about four times faster than bit by bit. */
uint32_t crc32_zlib(uint32_t crc, const void *data, size_t length)
{
    static const uint32_t table[16] = {
        0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
        0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
        0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
        0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu};
    const uint8_t *p = (const uint8_t *)data;
    crc = ~crc;
    while(length-- != 0u)
    {
        crc ^= *p++;
        crc = (crc >> 4) ^ table[crc & 15u];
        crc = (crc >> 4) ^ table[crc & 15u];
    }
    return ~crc;
}

uint32_t crc32_u8(uint32_t crc, uint8_t value)
{
    return crc32_zlib(crc, &value, 1u);
}

uint32_t crc32_u16(uint32_t crc, uint16_t value)
{
    const uint8_t bytes[2] = {(uint8_t)value, (uint8_t)(value >> 8)};
    return crc32_zlib(crc, bytes, sizeof(bytes));
}

uint32_t crc32_u32(uint32_t crc, uint32_t value)
{
    const uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8),
                              (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    return crc32_zlib(crc, bytes, sizeof(bytes));
}

uint32_t crc32_float(uint32_t crc, float value)
{
    uint32_t bits;
    _Static_assert(sizeof(bits) == sizeof(value), "a float has 32 bits");
    memcpy(&bits, &value, sizeof(bits));
    return crc32_u32(crc, bits);
}

static uint8_t crc8_step(uint8_t crc, uint8_t value)
{
    crc ^= value;
    for(uint32_t bit = 0u; bit < 8u; bit++)
    {
        crc = ((crc & 0x80u) != 0u) ? (uint8_t)((crc << 1) ^ 0x1Du) : (uint8_t)(crc << 1);
    }
    return crc;
}

uint8_t crc8_j1850_frame(uint16_t can_id, const uint8_t *data, size_t length)
{
    uint8_t crc = crc8_step(0xFFu, (uint8_t)(can_id >> 8));
    crc = crc8_step(crc, (uint8_t)can_id);
    while(length-- != 0u)
    {
        crc = crc8_step(crc, *data++);
    }
    return (uint8_t)~crc;
}
