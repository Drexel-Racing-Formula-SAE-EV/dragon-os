/* can_tx.c - see can_tx.h. Author: Mahad Faisal* (2026) */
#include "platform/can/can_tx.h"

#if defined(__arm__)
#include "stm32f7xx.h"
static inline uint32_t lock(void) { const uint32_t before = __get_PRIMASK(); __disable_irq(); return before; }
static inline void unlock(uint32_t before) { __set_PRIMASK(before); }
#else
static inline uint32_t lock(void) { return 0u; }
static inline void unlock(uint32_t before) { (void)before; }
#endif

static volatile uint32_t owner[CAN_MAILBOXES];  /* tag of the message in each mailbox, 0: free */
volatile uint32_t can_tx_strays;

bool can_tx_send(uint32_t tag, const can_frame_t *frame)
{
    if(tag == 0u) return false;
    const uint32_t before = lock();         /* so its result cannot come before its owner is known */
    unsigned i = 0u;
    while((i < CAN_MAILBOXES) && ((owner[i] != 0u) || !can_send(i, frame))) i++;
    if(i < CAN_MAILBOXES) owner[i] = tag;
    unlock(before);
    return i < CAN_MAILBOXES;
}

void can_tx_cancel(uint32_t tag)
{
    if(tag == 0u) return;
    const uint32_t before = lock();         /* so the mailbox cannot get a new message in between */
    for(unsigned i = 0u; i < CAN_MAILBOXES; i++)
    {
        if(owner[i] == tag) can_cancel((uint8_t)(1u << i));
    }
    unlock(before);
}

unsigned can_tx_waiting(void)
{
    unsigned n = 0u;
    for(unsigned i = 0u; i < CAN_MAILBOXES; i++) n += (owner[i] != 0u) ? 1u : 0u;
    return n;
}

unsigned can_tx_results(const can_events_t *events, can_done_t done[CAN_MAILBOXES])
{
    unsigned n = 0u;
    for(unsigned i = 0u; i < CAN_MAILBOXES; i++)
    {
        const uint8_t bit = (uint8_t)(1u << i);
        const can_result_t result = (events->sent & bit) ? CAN_SENT : (events->lost & bit) ? CAN_LOST :
                                    (events->failed & bit) ? CAN_FAILED : CAN_CANCELLED;
        if(((events->sent | events->lost | events->failed | events->cancelled) & bit) == 0u) continue;
        if(owner[i] == 0u)
        {
            can_tx_strays++;
            continue;
        }
        done[n++] = (can_done_t){ owner[i], result };
        owner[i] = 0u;
    }
    return n;
}

bool can_tx_restart(const can_config_t *config, can_done_t done[CAN_MAILBOXES], unsigned *count)
{
    unsigned n = 0u;
    const uint32_t before = lock();
    const bool ok = can_start(config);      /* from here on nothing old is sent or reported */
    for(unsigned i = 0u; i < CAN_MAILBOXES; i++)
    {
        if(owner[i] != 0u) done[n++] = (can_done_t){ owner[i], CAN_UNKNOWN };
        owner[i] = 0u;
    }
    unlock(before);
    *count = n;
    return ok;
}
