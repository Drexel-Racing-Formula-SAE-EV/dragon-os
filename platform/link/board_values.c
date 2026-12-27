/* board_values.c - see board_values.h. Author: Mahad Faisal* (2026) */
#include "platform/link/board_values.h"

#include <stddef.h>
#include <string.h>

#include "can/generated/ams_ecu_messages.h"
#include "platform/health/chip_supply.h"

static uint32_t held_bits(const der_values_t *v)
{
    uint32_t bits = 0u;
    for(uint32_t i = 0u; i < v->hold_count; i++) bits |= v->held[i].on ? (1u << i) : 0u;
    return bits;
}

uint32_t der_board_value(const der_values_t *v, uint8_t which, can_bus_errors_t can)
{
    switch(which)
    {
        case DER_HELD: return held_bits(v);
        case DER_MESSAGE_LIST: return CAN_MESSAGES_HASH;
        case DER_CAN_SEND_ERRORS: return can.sending;
        case DER_CAN_RECV_ERRORS: return can.receiving;
        case DER_ANSWERED: return v->answered;
        case DER_DROPPED: return v->dropped;
        case DER_SUPPLY: return chip_supply_get().supply_mv;
        case DER_CHIP_TEMP: return (uint32_t)(int32_t)chip_supply_get().temp_deci_c;
        default: return 0u;
    }
}

void der_crash_range(const crash_record_t *r, uint32_t *first, uint32_t *next)
{
    *first = (r != NULL) ? r->sequence : 0u;
    *next = (r != NULL) ? (r->sequence + 1u) : 0u;
}

uint32_t der_crash_word(const crash_record_t *r, const crash_calls_t *calls, uint8_t word)
{
    const uint32_t at = 4u * word;
    uint32_t out = 0u;
    if(at < sizeof(*r)) memcpy(&out, (const uint8_t *)r + at, 4u);
    else if(calls != NULL) memcpy(&out, (const uint8_t *)calls + (at - sizeof(*r)), 4u);
    return out;
}
