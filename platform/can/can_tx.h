/* Who owns which mailbox. Every message that can_tx_send() takes gets exactly one final
 * result, also when the controller is started again. It keeps no queue, so a message cannot get
 * old here after its last check. Plain C, also runs on a PC. Author: Mahad Faisal* (2026) */
#ifndef PLATFORM_CAN_TX_H
#define PLATFORM_CAN_TX_H

#include "platform/can/can.h"

typedef enum
{
    CAN_SENT = 1,
    CAN_LOST,
    CAN_FAILED,
    CAN_CANCELLED,
    CAN_UNKNOWN,                    /* it waited when the controller was started again */
} can_result_t;

typedef struct
{
    uint32_t tag;
    can_result_t result;
} can_done_t;

/* tag: the board's own number for the message, not 0. False: no free mailbox, nothing was taken. */
bool can_tx_send(uint32_t tag, const can_frame_t *frame);
void can_tx_cancel(uint32_t tag);           /* the result still comes, and can be CAN_SENT */
unsigned can_tx_waiting(void);              /* messages without a result */
/* In the interrupt, with what can_events() returned. Returns how many are in `done`. */
unsigned can_tx_results(const can_events_t *events, can_done_t done[CAN_MAILBOXES]);
/* Use this and not can_start() when messages can be waiting. Same result as can_start(). */
bool can_tx_restart(const can_config_t *config, can_done_t done[CAN_MAILBOXES], unsigned *count);
extern volatile uint32_t can_tx_strays;     /* results nobody waited for: always 0 */

#endif
