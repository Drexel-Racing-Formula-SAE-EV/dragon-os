/* lib_test.c - checksums against known values and the old bit-by-bit loops, limits, byte order.
 * Author: Mahad Faisal* (2026) */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform/lib/bytes.h"
#include "platform/lib/crc.h"
#include "platform/lib/num.h"

/* The loop that eight files had before crc.c. */
static uint32_t old_crc32(const uint8_t *p, size_t n)
{
    uint32_t crc = UINT32_MAX;
    while(n-- != 0u)
    {
        crc ^= *p++;
        for(uint32_t bit = 0u; bit < 8u; bit++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

static uint8_t old_crc8(uint16_t id, const uint8_t payload[7])
{
    uint8_t bytes[9] = {(uint8_t)(id >> 8), (uint8_t)id};
    memcpy(&bytes[2], payload, 7u);
    uint8_t crc = 0xFFu;
    for(uint8_t i = 0u; i < sizeof(bytes); i++)
    {
        crc ^= bytes[i];
        for(uint8_t bit = 0u; bit < 8u; bit++)
            crc = ((crc & 0x80u) != 0u) ? (uint8_t)((crc << 1) ^ 0x1Du) : (uint8_t)(crc << 1);
    }
    return (uint8_t)(crc ^ 0xFFu);
}

static void checksums(void)
{
    assert(crc32_zlib(0u, "123456789", 9u) == 0xCBF43926u); /* the published check value */
    assert(crc32_zlib(0u, NULL, 0u) == 0u);
    for(uint32_t run = 0u; run < 100000u; run++)
    {
        uint8_t data[40];
        for(size_t i = 0u; i < sizeof(data); i++) data[i] = (uint8_t)rand();
        const size_t n = (size_t)rand() % (sizeof(data) + 1u), cut = (n == 0u) ? 0u : (size_t)rand() % n;
        assert(crc32_zlib(0u, data, n) == old_crc32(data, n));
        assert(crc32_zlib(crc32_zlib(0u, data, cut), &data[cut], n - cut) == old_crc32(data, n));

        uint32_t word; uint16_t half; float number;
        memcpy(&word, data, 4u); memcpy(&half, &data[4], 2u); memcpy(&number, &data[7], 4u);
        assert(crc32_float(crc32_u8(crc32_u16(crc32_u32(0u, word), half), data[6]), number) == old_crc32(data, 11u));

        const uint16_t id = (uint16_t)(rand() & 0x7FF);
        assert(crc8_j1850_frame(id, data, 7u) == old_crc8(id, data));
    }
}

static void numbers(void)
{
    assert(clampf(-2.0f, -1.0f, 1.0f) == -1.0f && clampf(2.0f, -1.0f, 1.0f) == 1.0f);
    assert(clampf(0.5f, -1.0f, 1.0f) == 0.5f && isnan(clampf(NAN, -1.0f, 1.0f)));
    assert(clampf(INFINITY, -1.0f, 1.0f) == 1.0f);

    assert(sat_add_u32(UINT32_MAX - 2u, 2u) == UINT32_MAX && sat_add_u32(UINT32_MAX - 2u, 3u) == UINT32_MAX);
    assert(sat_add_u32(1u, 2u) == 3u);
    uint32_t count = UINT32_MAX - 1u;
    sat_count(&count); sat_count(&count); sat_count(NULL);
    assert(count == UINT32_MAX);
    count = 5u; sat_count_add(&count, 7u); sat_count_add(NULL, 1u);
    assert(count == 12u);
    volatile uint32_t shared = UINT32_MAX - 1u;
    sat_count_volatile(&shared); sat_count_volatile(&shared);
    assert(shared == UINT32_MAX);
    uint8_t small = 254u;
    sat_count_u8(&small); sat_count_u8(&small);
    assert(small == 255u && sat_u16(65536u) == 65535u && sat_u16(65535u) == 65535u && sat_u16(7u) == 7u);
}

static void bytes(void)
{
    uint8_t to[10]; memset(to, 0xAA, sizeof(to));
    put_be16(&to[0], 0x1234u); put_be24(&to[2], 0xFF567890u); put_be32(&to[5], 0x9ABCDEF0u);
    const uint8_t want[10] = {0x12, 0x34, 0x56, 0x78, 0x90, 0x9A, 0xBC, 0xDE, 0xF0, 0xAA};
    assert(memcmp(to, want, sizeof(want)) == 0);
    assert(get_be16(&to[0]) == 0x1234u && get_be32(&to[5]) == 0x9ABCDEF0u);
}

int main(void)
{
    checksums();
    numbers();
    bytes();
    puts("PASS checksums as before, limits and byte order");
    return 0;
}
