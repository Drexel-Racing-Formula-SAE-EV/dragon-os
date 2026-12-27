/*
 * board_values.h - the values and lists that every board has (values.h): what it is, its CAN error
 * counters, its supply, and the last crash.
 *
 * A board's table names them with the DER_ROWS_ macros. f is the board's own function for values
 * that are not one variable: it answers DER_COMMIT, DER_UPTIME and DER_STARTS itself, and hands
 * the rest to der_board_value().
 * Author: Mahad Faisal* (2026)
 */
#ifndef BOARD_VALUES_H
#define BOARD_VALUES_H
#include "platform/can/can.h"
#include "platform/link/values.h"
#include "platform/log/crash_log.h"

/* From 128, so that a board counts its own from 0. */
enum { DER_COMMIT = 128, DER_UPTIME, DER_STARTS, DER_HELD, DER_MESSAGE_LIST, DER_CAN_SEND_ERRORS, DER_CAN_RECV_ERRORS,
       DER_ANSWERED, DER_DROPPED, DER_SUPPLY, DER_CHIP_TEMP };

/* held: bit n is held value n, bench only. */
#define DER_ROWS_ABOUT(f) \
    DER_CALL("commit", "hex", 1.0f, DER_U32, f, DER_COMMIT), DER_CALL("uptime", "s", 0.001f, DER_U32, f, DER_UPTIME), \
    DER_CALL("starts", "", 1.0f, DER_U32, f, DER_STARTS), DER_CALL("held", "", 1.0f, DER_U8, f, DER_HELD), \
    DER_CALL("message_list", "hex", 1.0f, DER_U32, f, DER_MESSAGE_LIST)
#define DER_ROWS_CAN_ERRORS(f) \
    DER_CALL("can_send_errors", "", 1.0f, DER_U8, f, DER_CAN_SEND_ERRORS), \
    DER_CALL("can_recv_errors", "", 1.0f, DER_U8, f, DER_CAN_RECV_ERRORS)
#define DER_ROWS_LIVE(f) \
    DER_CALL("live_answered", "", 1.0f, DER_U32, f, DER_ANSWERED), DER_CALL("live_dropped", "", 1.0f, DER_U32, f, DER_DROPPED)
#define DER_ROWS_SUPPLY(f) \
    DER_CALL("board_supply", "V", 0.001f, DER_U16, f, DER_SUPPLY), DER_CALL("board_temp", "C", 0.1f, DER_I16, f, DER_CHIP_TEMP)

/* can: from can_bus_errors(). */
uint32_t der_board_value(const der_values_t *v, uint8_t which, can_bus_errors_t can);

/* DER_LIST_CRASH: the record, then its calls. r NULL: no crash known, calls NULL: no calls known. */
#define DER_CRASH_WORDS ((uint8_t)((sizeof(crash_record_t) + sizeof(crash_calls_t)) / 4u))
void der_crash_range(const crash_record_t *r, uint32_t *first, uint32_t *next);
uint32_t der_crash_word(const crash_record_t *r, const crash_calls_t *calls, uint8_t word);
#endif
