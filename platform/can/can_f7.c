/* can.h on the STM32F767: CAN1, by register (RM0410, chapter 40). Author: Mahad Faisal* (2026) */
#include "platform/can/can.h"
#include "stm32f7xx.h"

#define CLOCK_KHZ 54000u                /* APB1. ci checks it against the CubeMX project */
#define BIT_QUANTA 18u                  /* 1 + 15 before the sample point, 2 after it: 89 % */
#define BANKS 14u                       /* of CAN1, the others belong to CAN2 */
#define ANSWER_LOOPS 10000u             /* about 1 ms, the chip needs a few clocks */
#define MCR_DBF (1u << 16)              /* on after a reset: CAN stops while a debugger holds the chip */
#define TX_DONE (CAN_TSR_RQCP0 | CAN_TSR_RQCP1 | CAN_TSR_RQCP2)

static volatile bool held;
static uint32_t send_interrupt;         /* TMEIE, or 0 when the board polls */

static void set_filters(const can_filter_t *filter, uint32_t count)
{
    uint32_t list = 0u, wide = 0u, fifo1 = 0u, active = 0u;
    CAN1->FMR = CAN_FMR_FINIT | (BANKS << CAN_FMR_CAN2SB_Pos);
    CAN1->FA1R = 0u;
    for(uint32_t i = 0u; i < count; i++)
    {
        if(filter[i].disabled) continue;
        active |= 1u << i;
        CAN1->sFilterRegister[i].FR1 = filter[i].fr1;
        CAN1->sFilterRegister[i].FR2 = filter[i].fr2;
        list |= (filter[i].list ? 1u : 0u) << i;
        wide |= (filter[i].wide ? 1u : 0u) << i;
        fifo1 |= (filter[i].fifo & 1u) << i;
    }
    CAN1->FM1R = list;
    CAN1->FS1R = wide;
    CAN1->FFA1R = fifo1;
    CAN1->FA1R = active;
    CAN1->FMR = BANKS << CAN_FMR_CAN2SB_Pos;
}

/* The reset gives the same known state after power-up and after any fault. After it the
 * controller waits for 11 free bits by itself, so nothing here waits for the bus. */
bool can_start(const can_config_t *c)
{
    RCC->APB1ENR |= RCC_APB1ENR_CAN1EN;
    RCC->APB1RSTR |= RCC_APB1RSTR_CAN1RST;
    RCC->APB1RSTR &= ~RCC_APB1RSTR_CAN1RST;
    (void)RCC->APB1RSTR;                /* the reset has ended before the next line */
    held = false;
    send_interrupt = 0u;
    if((c == 0) || (c->kbps == 0u) || ((CLOCK_KHZ % (BIT_QUANTA * c->kbps)) != 0u) || (c->filters > BANKS))
    {
        return false;
    }

    CAN1->MCR = MCR_DBF | CAN_MCR_INRQ; /* out of sleep, into the set-up mode */
    for(uint32_t i = 0u; (CAN1->MSR & (CAN_MSR_INAK | CAN_MSR_SLAK)) != CAN_MSR_INAK; i++)
    {
        if(i >= ANSWER_LOOPS) return false;
    }
    CAN1->BTR = (1u << CAN_BTR_SJW_Pos) | (1u << CAN_BTR_TS2_Pos) | (14u << CAN_BTR_TS1_Pos) |
                ((CLOCK_KHZ / (BIT_QUANTA * c->kbps)) - 1u);
    set_filters(c->filter, c->filters);

    send_interrupt = c->send_events ? CAN_IER_TMEIE : 0u;
    CAN1->IER = send_interrupt |
        ((c->receive_events & 1u) ? (CAN_IER_FMPIE0 | CAN_IER_FOVIE0) : 0u) |
        ((c->receive_events & 2u) ? (CAN_IER_FMPIE1 | CAN_IER_FOVIE1) : 0u) |
        (c->bus_off_events ? (CAN_IER_BOFIE | CAN_IER_ERRIE) : 0u) |
        (c->error_events ? (CAN_IER_EWGIE | CAN_IER_EPVIE | CAN_IER_LECIE | CAN_IER_ERRIE) : 0u);
    CAN1->MCR = MCR_DBF | CAN_MCR_ABOM | CAN_MCR_AWUM | (c->retry ? 0u : CAN_MCR_NART);
    return true;
}

can_state_t can_state(void)
{
    if((CAN1->ESR & CAN_ESR_BOFF) != 0u) return CAN_BUS_OFF;
    return ((CAN1->MSR & (CAN_MSR_INAK | CAN_MSR_SLAK)) != 0u) ? CAN_JOINING : CAN_ON_BUS;
}

can_bus_errors_t can_bus_errors(void)
{
    const uint32_t r = CAN1->ESR;
    return (can_bus_errors_t){
        .sending = (uint8_t)((r & CAN_ESR_TEC) >> CAN_ESR_TEC_Pos),
        .receiving = (uint8_t)((r & CAN_ESR_REC) >> CAN_ESR_REC_Pos),
        .warning = (r & CAN_ESR_EWGF) != 0u,
        .passive = (r & CAN_ESR_EPVF) != 0u,
        .bus_off = (r & CAN_ESR_BOFF) != 0u,
    };
}

uint8_t can_error_type(void)
{
    const uint8_t type = (uint8_t)((CAN1->ESR & CAN_ESR_LEC) >> CAN_ESR_LEC_Pos);
    CAN1->ESR = CAN_ESR_LEC;            /* 7: the chip never writes it, so the next error shows */
    return (type == 7u) ? 0u : type;
}

/* The flags are cleared by writing 1, so write exactly those that were read: anything newer
 * stays, and gives the next interrupt. */
can_events_t can_events(void)
{
    can_events_t e = {0};
    const uint32_t tsr = CAN1->TSR;
    const uint32_t done = held ? 0u : (tsr & TX_DONE);
    if(done != 0u) CAN1->TSR = done;    /* takes TXOK, ALST and TERR with it */
    for(uint32_t i = 0u; i < CAN_MAILBOXES; i++)
    {
        const uint32_t flags = tsr >> (8u * i);
        const uint8_t bit = (uint8_t)(1u << i);
        if((done & (CAN_TSR_RQCP0 << (8u * i))) == 0u) continue;
        if((flags & CAN_TSR_TXOK0) != 0u) e.sent |= bit;
        else if((flags & CAN_TSR_ALST0) != 0u) e.lost |= bit;
        else if((flags & CAN_TSR_TERR0) != 0u) e.failed |= bit;
        else e.cancelled |= bit;
    }

    const uint32_t rf0 = CAN1->RF0R, rf1 = CAN1->RF1R;
    if((rf0 & CAN_RF0R_FOVR0) != 0u)
    {
        CAN1->RF0R = CAN_RF0R_FOVR0;
        e.overrun |= 1u;
    }
    if((rf1 & CAN_RF1R_FOVR1) != 0u)
    {
        CAN1->RF1R = CAN_RF1R_FOVR1;
        e.overrun |= 2u;
    }
    e.waiting = (uint8_t)((((rf0 & CAN_RF0R_FMP0) != 0u) ? 1u : 0u) | (((rf1 & CAN_RF1R_FMP1) != 0u) ? 2u : 0u));

    if((CAN1->MSR & CAN_MSR_ERRI) != 0u)
    {
        CAN1->MSR = CAN_MSR_ERRI;
        e.error = true;
    }
    return e;
}

static volatile uint32_t *fifo_register(unsigned fifo) { return (fifo == 0u) ? &CAN1->RF0R : &CAN1->RF1R; }

bool can_take_overrun(unsigned fifo)
{
    if(fifo > 1u) return false;
    volatile uint32_t *const rf = fifo_register(fifo);
    if((*rf & CAN_RF0R_FOVR0) == 0u) return false;
    *rf = CAN_RF0R_FOVR0;
    return true;
}

bool can_waiting(unsigned fifo)
{
    if(fifo > 1u) return false;
    volatile uint32_t *const rf = fifo_register(fifo);
    /* The release of the message before takes a few clocks. */
    for(uint32_t i = 0u; (i < 100u) && ((*rf & CAN_RF0R_RFOM0) != 0u); i++) {}
    return (*rf & CAN_RF0R_FMP0) != 0u;
}

bool can_receive(unsigned fifo, can_frame_t *f)
{
    if(!can_waiting(fifo)) return false;

    const CAN_FIFOMailBox_TypeDef *const m = &CAN1->sFIFOMailBox[fifo];
    const uint32_t ir = m->RIR, length = m->RDTR & CAN_RDT0R_DLC, low = m->RDLR, high = m->RDHR;
    *fifo_register(fifo) = CAN_RF0R_RFOM0;               /* only this bit: reading and writing back erases an overrun */
    f->ext = (ir & CAN_RI0R_IDE) != 0u;
    f->remote = (ir & CAN_RI0R_RTR) != 0u;
    f->id = f->ext ? (ir >> CAN_RI0R_EXID_Pos) : (ir >> CAN_RI0R_STID_Pos);
    f->dlc = (uint8_t)((length > 8u) ? 8u : length);
    __builtin_memcpy(&f->data[0], &low, 4u);
    __builtin_memcpy(&f->data[4], &high, 4u);
    return true;
}

uint8_t can_busy(void)
{
    const uint32_t tsr = CAN1->TSR;
    uint8_t busy = 0u;
    for(uint32_t i = 0u; i < CAN_MAILBOXES; i++)
    {
        if(((tsr & (CAN_TSR_TME0 << i)) == 0u) || ((tsr & (CAN_TSR_RQCP0 << (8u * i))) != 0u))
        {
            busy |= (uint8_t)(1u << i);
        }
    }
    return busy;
}

bool can_send(unsigned i, const can_frame_t *f)
{
    if((i >= CAN_MAILBOXES) || (f->dlc > 8u) || ((can_busy() & (1u << i)) != 0u)) return false;
    CAN_TxMailBox_TypeDef *const m = &CAN1->sTxMailBox[i];
    uint32_t low, high;
    __builtin_memcpy(&low, &f->data[0], 4u);
    __builtin_memcpy(&high, &f->data[4], 4u);
    m->TDTR = f->dlc;
    m->TDLR = low;
    m->TDHR = high;
    m->TIR = (f->ext ? ((f->id << CAN_TI0R_EXID_Pos) | CAN_TI0R_IDE) : (f->id << CAN_TI0R_STID_Pos)) |
             (f->remote ? CAN_TI0R_RTR : 0u) | CAN_TI0R_TXRQ;
    return true;
}

/* Writes only the requests: the results of the other mailboxes are in the same register. */
void can_cancel(uint8_t mailboxes)
{
    CAN1->TSR = ((mailboxes & 1u) ? CAN_TSR_ABRQ0 : 0u) | ((mailboxes & 2u) ? CAN_TSR_ABRQ1 : 0u) |
                ((mailboxes & 4u) ? CAN_TSR_ABRQ2 : 0u);
}

void can_hold_results(bool hold)
{
    const uint32_t before = __get_PRIMASK();
    __disable_irq();
    held = hold;
    if(hold) CAN1->IER &= ~CAN_IER_TMEIE;
    else CAN1->IER |= send_interrupt;
    __set_PRIMASK(before);
}
