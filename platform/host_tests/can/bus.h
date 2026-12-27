/* What the tests can do to the other side of the CAN controller. On a PC can_pc.c does it, in
 * the emulated chip emulate.py. Author: Mahad Faisal* (2026) */
#ifndef BUS_H
#define BUS_H
#include "platform/can/can.h"

void bus_reset(void);                       /* power off and on, bus free */
void bus_blocked(bool blocked);             /* somebody holds the bus low */
void bus_off(bool off);
void bus_errors(uint32_t type, uint32_t sending, uint32_t receiving);
void bus_frame(const can_frame_t *frame);   /* arrives, and goes through the filters */
void bus_frame_late(const can_frame_t *frame);  /* arrives while the next can_receive() is reading */
void bus_talking(uint32_t mailbox);         /* its message is on the wire: cannot be stopped */
typedef enum { BUS_SENT, BUS_LOST, BUS_FAILED } bus_end_t;
void bus_end(uint32_t mailbox, bus_end_t how);
uint32_t bus_wants(void);                   /* mailboxes that ask to be sent */
void bus_mailbox(uint32_t mailbox, can_frame_t *frame);
bool bus_interrupt(void);                   /* an interrupt is waiting */
#endif
