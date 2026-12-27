/* The chip's CAN controller. It sends and receives single messages and knows nothing about
 * what they mean, about tasks or faults: each board decides what to send, when, and what a
 * lost message or a bus-off is worth. Whoever sends from more than one place uses can_tx.h.
 * Author: Mahad Faisal* (2026) */
#ifndef PLATFORM_CAN_H
#define PLATFORM_CAN_H

#include <stdbool.h>
#include <stdint.h>

#define CAN_MAILBOXES 3u

typedef struct
{
    uint32_t id;
    uint8_t data[8];
    uint8_t dlc;
    bool ext, remote;
} can_frame_t;

/* One filter bank as the chip wants it. Use the macros. */
typedef struct
{
    uint32_t fr1, fr2;
    uint8_t fifo;
    bool list, wide, disabled;
} can_filter_t;

#define CAN_FILTER_ID(id) (((uint32_t)(id) & 0x7FFu) << 5u)
/* Four 11-bit ids, data messages only. Repeat one to fill the places. */
#define CAN_FILTER_LIST(to_fifo, a, b, c, d) \
    { (CAN_FILTER_ID(d) << 16u) | CAN_FILTER_ID(b), (CAN_FILTER_ID(c) << 16u) | CAN_FILTER_ID(a), (to_fifo), true, false, false }
/* 11-bit data messages whose id is the same as `first` in the bits of `mask`. A message that is
 * also on a list goes where the list says. */
#define CAN_FILTER_RANGE(to_fifo, first, mask) \
    { ((CAN_FILTER_ID(mask) | 0x18u) << 16u) | CAN_FILTER_ID(first), \
      ((CAN_FILTER_ID(mask) | 0x18u) << 16u) | CAN_FILTER_ID(first), (to_fifo), false, false, false }
/* One 29-bit id, data messages only. Beats the two above. */
#define CAN_FILTER_EXT(to_fifo, id) { ((uint32_t)(id) << 3u) | 4u, 0xFFFFFFFEu, (to_fifo), false, true, false }

typedef struct
{
    uint16_t kbps;                  /* 1000, 500 or 250 */
    bool retry;                     /* false: one try for each message */
    const can_filter_t *filter;
    uint8_t filters;                /* 14 at most */
    bool send_events;               /* interrupt when a message is sent or was not */
    uint8_t receive_events;         /* interrupt for messages and overruns, one bit for each FIFO */
    bool bus_off_events;
    bool error_events;              /* also at 96 and 128 counted errors, and for each bus error */
} can_config_t;

/* One bit for each mailbox or FIFO. Everything but `waiting` is reported once. */
typedef struct
{
    uint8_t sent;
    uint8_t lost;                   /* another message had priority */
    uint8_t failed;                 /* no acknowledge, or a bus error */
    uint8_t cancelled;
    uint8_t waiting;                /* FIFO with messages */
    uint8_t overrun;                /* FIFO that was full, so a message is gone */
    bool error;                     /* look at can_bus_errors() and can_error_type() */
} can_events_t;

typedef struct
{
    uint8_t sending, receiving;     /* the chip's counters */
    bool warning, passive, bus_off; /* over 95, over 127, over 255 */
} can_bus_errors_t;

typedef enum { CAN_JOINING, CAN_ON_BUS, CAN_BUS_OFF } can_state_t;

/* Resets the controller and starts it, also after any fault. What still waited is never sent.
 * Does not wait for the bus: the controller joins by itself once the bus is free, and comes back
 * by itself after a bus-off. Pins and interrupt priorities are the board's. False, and CAN is off:
 * the settings are not possible, or the controller does not answer. */
bool can_start(const can_config_t *config);
can_state_t can_state(void);
can_events_t can_events(void);              /* call first in every CAN interrupt */
can_bus_errors_t can_bus_errors(void);
/* The newest bus error since the last call: 1 stuff, 2 form, 3 acknowledge, 4 and 5 bit, 6 checksum.
 * 0: none, or a message went well after it. */
uint8_t can_error_type(void);
bool can_receive(unsigned fifo, can_frame_t *frame);    /* false: empty */
bool can_waiting(unsigned fifo);
bool can_take_overrun(unsigned fifo);      /* for a polled FIFO, with CAN IRQs masked */
bool can_send(unsigned mailbox, const can_frame_t *frame);  /* false: mailbox in use, or more than 8 bytes */
uint8_t can_busy(void);                     /* mailboxes with a message or a result not yet reported */
void can_cancel(uint8_t mailboxes);         /* the result still comes as an event, and can be `sent` */
/* true: results stay in the chip, so that a task can load a mailbox undisturbed. */
void can_hold_results(bool hold);

#endif
