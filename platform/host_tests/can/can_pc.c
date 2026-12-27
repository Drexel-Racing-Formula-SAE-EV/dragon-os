/* The CAN controller on a PC, for tests: can.h and the other side of it, bus.h.
 * Author: Mahad Faisal* (2026) */
#include <string.h>
#include "bus.h"

static struct
{
    can_frame_t mailbox[CAN_MAILBOXES], fifo[2][3], late;
    uint8_t wants, talking, stop, sent, lost, failed, cancelled;
    uint8_t count[2], overrun;
    bool held, blocked, off, error, late_set, running;
    can_bus_errors_t errors;
    uint8_t type;
    can_config_t config;
} s;

static uint8_t results(void) { return s.sent | s.lost | s.failed | s.cancelled; }

bool can_start(const can_config_t *c)
{
    const bool blocked = s.blocked;
    memset(&s, 0, sizeof(s));
    s.blocked = blocked;
    if(c == NULL || (c->kbps != 1000u && c->kbps != 500u && c->kbps != 250u) || c->filters > 14u) return false;
    s.config = *c; s.running = true;
    return true;
}
can_state_t can_state(void) { return s.off ? CAN_BUS_OFF : (!s.running || s.blocked) ? CAN_JOINING : CAN_ON_BUS; }
can_events_t can_events(void)
{
    can_events_t e = { .overrun = s.overrun, .error = s.error,
                       .waiting = (uint8_t)((s.count[0] ? 1u : 0u) | (s.count[1] ? 2u : 0u)) };
    s.overrun = 0u; s.error = false;
    if(!s.held)
    {
        e.sent = s.sent; e.lost = s.lost; e.failed = s.failed; e.cancelled = s.cancelled;
        s.sent = s.lost = s.failed = s.cancelled = 0u;
    }
    return e;
}
can_bus_errors_t can_bus_errors(void) { return s.errors; }
uint8_t can_error_type(void) { const uint8_t t = s.type; s.type = 0u; return t; }
bool can_waiting(unsigned fifo) { return fifo < 2u && s.count[fifo] != 0u; }
bool can_take_overrun(unsigned fifo)
{
    if(fifo > 1u) return false;
    const uint8_t bit = (uint8_t)(1u << fifo);
    const bool overrun = (s.overrun & bit) != 0u;
    s.overrun &= (uint8_t)~bit;
    return overrun;
}
bool can_receive(unsigned fifo, can_frame_t *f)
{
    if(fifo > 1u || s.count[fifo] == 0u) return false;
    *f = s.fifo[fifo][0];
    if(f->dlc > 8u) f->dlc = 8u;
    if(s.late_set) { s.late_set = false; bus_frame(&s.late); }
    memmove(&s.fifo[fifo][0], &s.fifo[fifo][1], 2u * sizeof(*f));
    s.count[fifo]--;
    return true;
}
uint8_t can_busy(void) { return s.wants | results(); }
bool can_send(unsigned i, const can_frame_t *f)
{
    if(i >= CAN_MAILBOXES || f->dlc > 8u || (can_busy() & (1u << i))) return false;
    s.mailbox[i] = *f; s.wants |= (uint8_t)(1u << i);
    return true;
}
void can_cancel(uint8_t m)
{
    s.stop |= m & s.wants & s.talking;
    m &= s.wants & (uint8_t)~s.talking;
    s.wants &= (uint8_t)~m; s.cancelled |= m;
}
void can_hold_results(bool hold) { s.held = hold; }

void bus_reset(void) { memset(&s, 0, sizeof(s)); }
void bus_blocked(bool b) { s.blocked = b; }
void bus_off(bool off) { s.off = s.errors.bus_off = off; if(off && s.config.bus_off_events) s.error = true; }
void bus_errors(uint32_t type, uint32_t sending, uint32_t receiving)
{
    s.type = (uint8_t)type;
    s.errors = (can_bus_errors_t){ .sending = (uint8_t)sending, .receiving = (uint8_t)receiving,
        .warning = sending > 95u || receiving > 95u, .passive = sending > 127u || receiving > 127u, .bus_off = s.off };
    if(s.config.error_events) s.error = true;
}
static int fifo_for(const can_frame_t *f)
{
    const uint32_t narrow = ((f->id & 0x7FFu) << 5) | (f->remote ? 0x10u : 0u) | (f->ext ? 8u : 0u) | (f->ext ? (f->id >> 15) & 7u : 0u);
    const uint32_t wide = (f->ext ? f->id << 3 | 4u : f->id << 21) | (f->remote ? 2u : 0u);
    for(int kind = 0; kind < 3; kind++) for(unsigned i = 0u; i < s.config.filters; i++)
    {
        const can_filter_t *x = &s.config.filter[i];
        if(x->disabled) continue;
        if(kind == 0 && x->wide && !x->list && ((wide ^ x->fr1) & x->fr2) == 0u) return x->fifo;
        if(kind == 1 && !x->wide && x->list && (narrow == (x->fr1 & 0xFFFFu) || narrow == x->fr1 >> 16 ||
                                                narrow == (x->fr2 & 0xFFFFu) || narrow == x->fr2 >> 16)) return x->fifo;
        if(kind == 2 && !x->wide && !x->list && (((narrow ^ x->fr1) & (x->fr1 >> 16)) == 0u ||
                                                 ((narrow ^ x->fr2) & (x->fr2 >> 16)) == 0u)) return x->fifo;
    }
    return -1;
}
void bus_frame(const can_frame_t *f)
{
    const int fifo = fifo_for(f);
    if(fifo < 0) return;
    if(s.count[fifo] == 3u) { s.fifo[fifo][2] = *f; s.overrun |= (uint8_t)(1u << fifo); }
    else s.fifo[fifo][s.count[fifo]++] = *f;
}
void bus_frame_late(const can_frame_t *f) { s.late = *f; s.late_set = true; }
void bus_talking(uint32_t i) { s.talking |= (uint8_t)(1u << i); }
void bus_end(uint32_t i, bus_end_t how)
{
    const uint8_t bit = (uint8_t)(1u << i);
    if((s.wants & bit) == 0u) return;
    const bool stop = (s.stop & bit) != 0u;
    s.talking &= (uint8_t)~bit;
    if(how != BUS_SENT && s.config.retry && !stop) return;
    s.wants &= (uint8_t)~bit; s.stop &= (uint8_t)~bit;
    if(how == BUS_SENT) s.sent |= bit; else if(how == BUS_LOST) s.lost |= bit; else s.failed |= bit;
}
uint32_t bus_wants(void) { return s.wants; }
void bus_mailbox(uint32_t i, can_frame_t *f) { *f = s.mailbox[i]; }
bool bus_interrupt(void)
{
    return (s.config.send_events && !s.held && results() != 0u) || s.error ||
        ((s.config.receive_events & 1u) && (s.count[0] || (s.overrun & 1u))) ||
        ((s.config.receive_events & 2u) && (s.count[1] || (s.overrun & 2u)));
}
