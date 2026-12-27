/* num.h - small number helpers. All inline, so they also work in fast-memory functions.
 * Author: Mahad Faisal* (2026) */
#ifndef PLATFORM_LIB_NUM_H
#define PLATFORM_LIB_NUM_H

#include <stddef.h>
#include <stdint.h>

#define NUM_INLINE static inline __attribute__((always_inline))

/* Keeps value between low and high. An invalid number (NaN) comes back unchanged, so check
 * for it first where it can happen. */
NUM_INLINE float clampf(float value, float low, float high)
{
    if(value < low) return low;
    if(value > high) return high;
    return value;
}

/* Sums and counters that stop at the largest value instead of starting again at 0. */
NUM_INLINE uint32_t sat_add_u32(uint32_t value, uint32_t amount)
{
    return ((UINT32_MAX - value) < amount) ? UINT32_MAX : (value + amount);
}

NUM_INLINE void sat_count_add(uint32_t *counter, uint32_t amount)
{
    if(counter != NULL) *counter = sat_add_u32(*counter, amount);
}

NUM_INLINE void sat_count(uint32_t *counter)
{
    if((counter != NULL) && (*counter != UINT32_MAX)) (*counter)++;
}

NUM_INLINE void sat_count_u8(uint8_t *counter)
{
    if((counter != NULL) && (*counter != UINT8_MAX)) (*counter)++;
}

/* For counters that an interrupt also touches. It doesn't lock: one side may write only. */
NUM_INLINE void sat_count_volatile(volatile uint32_t *counter)
{
    if((counter != NULL) && (*counter != UINT32_MAX)) (*counter)++;
}

NUM_INLINE uint16_t sat_u16(uint32_t value)
{
    return (value > UINT16_MAX) ? UINT16_MAX : (uint16_t)value;
}

#endif
