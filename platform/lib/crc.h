/* crc.h - the checksums both boards use. One copy: a record written by one file and
 * checked by another, or sent from one board to the other, uses the same code.
 * Author: Mahad Faisal* (2026) */
#ifndef PLATFORM_LIB_CRC_H
#define PLATFORM_LIB_CRC_H

#include <stddef.h>
#include <stdint.h>

/* CRC-32 as in zlib. Start with crc = 0. To go on over more data, pass the last result:
 * crc32_zlib(crc32_zlib(0, a, n), b, m) is the checksum of a followed by b. */
uint32_t crc32_zlib(uint32_t crc, const void *data, size_t length);

/* The same for single fields, low byte first, so padding in a struct doesn't count. */
uint32_t crc32_u8(uint32_t crc, uint8_t value);
uint32_t crc32_u16(uint32_t crc, uint16_t value);
uint32_t crc32_u32(uint32_t crc, uint32_t value);
uint32_t crc32_float(uint32_t crc, float value);

/* CRC-8 SAE J1850 of a CAN frame: the 11-bit ID, high byte first, then the data. With the
 * ID in it, valid data can't be accepted under the wrong ID. */
uint8_t crc8_j1850_frame(uint16_t can_id, const uint8_t *data, size_t length);

#endif
