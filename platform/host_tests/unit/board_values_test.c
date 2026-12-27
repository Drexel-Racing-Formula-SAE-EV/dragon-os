/* board_values_test.c - the values and lists of every board, asked for as a laptop does.
 * Author: Mahad Faisal* (2026) */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "can/generated/ams_ecu_messages.h"
#include "platform/health/chip_supply.h"
#include "platform/link/board_values.h"

chip_supply_t chip_supply_get(void) { return (chip_supply_t){.supply_mv = 3300u, .temp_deci_c = -55}; }

static der_values_t values;
static crash_record_t crash = {.sequence = 7u, .pc = 0x08020400u};
static crash_calls_t calls = {.sequence = 7u, .address = {0x08020500u}};
static bool with_calls = true;
static uint32_t special(uint8_t which) { return (which == DER_UPTIME) ? 1234u : der_board_value(&values, which, (can_bus_errors_t){.sending = 0x34u, .receiving = 0x12u}); }
static void range(uint32_t *first, uint32_t *next) { der_crash_range(&crash, first, next); }
static bool word(uint32_t number, uint8_t w, uint32_t *out)
{
    if(number != crash.sequence) return false;
    *out = der_crash_word(&crash, with_calls ? &calls : NULL, w);
    return true;
}
static const der_value_t table[] = {DER_ROWS_ABOUT(special), DER_ROWS_CAN_ERRORS(special), DER_ROWS_LIVE(special), DER_ROWS_SUPPLY(special)};
static const der_hold_t holds[2] = {{"fan", "%", 0.0f, 100.0f}, {"pump", "%", 0.0f, 50.0f}};
static der_held_t held[2] = {[1] = {.on = true}};
static const der_list_t lists[DER_LISTS] = {
    [DER_LIST_CRASH] = {.words = DER_CRASH_WORDS, .range = range, .read = word},
    [DER_LIST_HOLDS] = DER_HOLD_LIST,
};

static uint32_t ask(uint8_t op, uint8_t low, uint8_t high, uint8_t number, uint8_t status)
{
    static uint32_t now;
    const uint8_t request[8] = {op, low, high, 0u, number};
    uint8_t reply[8];
    uint32_t data;
    now += 1000u;
    assert(der_values_answer(&values, now, request, 8u, reply) && reply[3] == status);
    memcpy(&data, &reply[4], 4u);
    return data;
}
static uint32_t record(uint8_t list, uint8_t number, uint8_t w, uint8_t status)
{
    return ask(DER_OP_RECORD, number, (uint8_t)(w | (list << 5)), number, status);
}

int main(void)
{
    values = (der_values_t){.table = table, .count = 11u, .lists = lists, .holds = holds, .held = held, .hold_count = 2u};
    const uint32_t want[] = {0u, 1234u, 0u, 2u, CAN_MESSAGES_HASH, 0x34u, 0x12u, 7u, 0u, 3300u, (uint32_t)-55};
    assert(sizeof(table) / sizeof(table[0]) == 11u);
    for(uint8_t i = 0u; i < 11u; i++) assert(ask(DER_OP_READ, i, 0u, 0u, DER_OK) == want[i]);

    assert(ask(DER_OP_LIST, DER_LIST_CRASH, 0u, 0u, DER_OK) == 7u && ask(DER_OP_LIST, DER_LIST_CRASH, 1u, 0u, DER_OK) == 8u);
    assert(ask(DER_OP_LIST, DER_LIST_CRASH, 2u, 0u, DER_OK) == 32u);
    assert(record(DER_LIST_CRASH, 7u, 0u, DER_OK) == 7u && record(DER_LIST_CRASH, 7u, 18u, DER_OK) == 0x08020500u);
    with_calls = false;
    assert(record(DER_LIST_CRASH, 7u, 18u, DER_OK) == 0u);
    (void)record(DER_LIST_CRASH, 6u, 0u, DER_NOT_FOUND);

    assert(ask(DER_OP_LIST, DER_LIST_HOLDS, 1u, 0u, DER_OK) == 2u);
    char name[4];
    const uint32_t raw = record(DER_LIST_HOLDS, 1u, 0u, DER_OK);
    memcpy(name, &raw, 4u);
    assert(memcmp(name, "pump", 4u) == 0);
    (void)record(DER_LIST_HOLDS, 2u, 0u, DER_NOT_FOUND);
    (void)record(DER_LIST_HOLDS, 0u, DER_HOLD_WORDS, DER_BAD_PART);
    puts("PASS board values: rows, last crash and held values");
    return 0;
}
