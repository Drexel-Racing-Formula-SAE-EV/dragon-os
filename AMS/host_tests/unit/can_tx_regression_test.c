/* Focused September 2026 CAN fixes. Register-backed mock, real transport and
 * scheduler. The mock reports one snapshot of completions per interrupt.
 * No battery/MiL scenarios. Author: Mahad Faisal* (2026) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app/app.h"
#include "logic/faults/ams_safety.h"

#define CHECK(x) do { if(!(x)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); \
} } while(0)

app_data_t app;
static CAN_TypeDef regs;
static uint32_t tick, abort_mask, waited;
static bool bus_not_free, results_held;
static void (*on_state_read)(void);
static void (*critical_exit_hook)(void);
static uint32_t injected_busoff_tick;
static const uint32_t empty_mask = CAN_TSR_TME0 | CAN_TSR_TME1 | CAN_TSR_TME2;

uint32_t osKernelGetTickCount(void) { return tick; }
/* Time passes while the start waits for a bus that is not free. */
uint32_t HAL_GetTick(void) { return tick + (bus_not_free ? waited++ : 0u); }
void vPortEnterCritical(void) {}
void vPortExitCritical(void)
{
    if(critical_exit_hook != NULL)
    {
        void (*hook)(void) = critical_exit_hook;
        critical_exit_hook = NULL;
        hook();
    }
}
void set_bms(bool state) { CHECK(!state); }
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{ (void)port; (void)pin; CHECK(state == GPIO_PIN_RESET); }
void ams_fault_log_event(ams_fault_log_event_t event, uint16_t detail,
                         uint32_t a, uint32_t b)
{ (void)event; (void)detail; (void)a; (void)b; }

/* platform/can/can.h over plain registers. Results stay until can_events() reports them. */
bool can_start(const can_config_t *config)
{
    CHECK(config != NULL && config->send_events && config->bus_off_events);
    regs.IER = CAN_IT_TX_MAILBOX_EMPTY | CAN_IT_BUSOFF | CAN_IT_ERROR | CAN_IT_RX_FIFO0_MSG_PENDING;
    regs.TSR = empty_mask;
    for(unsigned i = 0u; i < CAN_MAILBOXES; i++) regs.sTxMailBox[i].TIR = 0u;
    results_held = false;
    return true;
}
can_state_t can_state(void)
{
    if(on_state_read != NULL)
    {
        void (*hook)(void) = on_state_read;
        on_state_read = NULL;
        hook();
    }
    if((regs.ESR & CAN_ESR_BOFF) != 0u) return CAN_BUS_OFF;
    return bus_not_free ? CAN_JOINING : CAN_ON_BUS;
}
uint8_t can_busy(void)
{
    uint8_t busy = 0u;
    for(unsigned i = 0u; i < CAN_MAILBOXES; i++)
        if((regs.TSR & (CAN_TSR_TME0 << i)) == 0u || (regs.TSR & (CAN_TSR_RQCP0 << (8u * i))) != 0u)
            busy |= (uint8_t)(1u << i);
    return busy;
}
bool can_send(unsigned i, const can_frame_t *frame)
{
    CHECK(i < CAN_MAILBOXES);
    if((can_busy() & (1u << i)) != 0u || frame->dlc > 8u) return false;
    memcpy((void *)&regs.sTxMailBox[i].TDLR, &frame->data[0], 4u);
    memcpy((void *)&regs.sTxMailBox[i].TDHR, &frame->data[4], 4u);
    regs.sTxMailBox[i].TDTR = frame->dlc;
    regs.sTxMailBox[i].TIR = (frame->ext ? (frame->id << CAN_TI0R_EXID_Pos) | CAN_ID_EXT :
                                           frame->id << CAN_TI0R_STID_Pos) | CAN_TI0R_TXRQ;
    regs.TSR &= ~(CAN_TSR_TME0 << i);
    return true;
}
void can_cancel(uint8_t mailboxes) { abort_mask |= mailboxes; }
void can_hold_results(bool hold) { results_held = hold; }
bool can_receive(unsigned fifo, can_frame_t *frame) { (void)fifo; (void)frame; return false; }

static void finish(unsigned i, uint32_t result)
{
    regs.sTxMailBox[i].TIR &= ~CAN_TI0R_TXRQ;
    regs.TSR |= (CAN_TSR_TME0 << i) | ((CAN_TSR_RQCP0 | result) << (8u * i));
}

can_events_t can_events(void)
{
    can_events_t events = {0};
    events.error = (regs.MSR & CAN_MSR_ERRI) != 0u;
    regs.MSR &= ~CAN_MSR_ERRI;
    if(results_held) return events;
    for(unsigned i = 0u; i < CAN_MAILBOXES; i++)
    {
        const uint32_t result = regs.TSR >> (8u * i);
        const uint8_t bit = (uint8_t)(1u << i);
        if((result & CAN_TSR_RQCP0) == 0u) continue;
        regs.TSR &= ~(0xFu << (8u * i));
        if((result & CAN_TSR_TXOK0) != 0u) events.sent |= bit;
        else if((result & CAN_TSR_ALST0) != 0u) events.lost |= bit;
        else if((result & CAN_TSR_TERR0) != 0u) events.failed |= bit;
        else events.cancelled |= bit;
    }
    return events;
}

/* Include to exercise the private fixed-mailbox loader as well as public API.
 * Unused RX functions are removed by --gc-sections. */
#include "drivers/can/canbus.c"
#include "drivers/can/canbus_tx.c"
#include "drivers/can/canbus_rx.c"
#include "drivers/can/canbus_errors.c"

static canbus_device_t *reset(void)
{
    memset(&app, 0, sizeof(app));
    memset(&regs, 0, sizeof(regs));
    regs.TSR = empty_mask;
    regs.IER = CAN_IT_TX_MAILBOX_EMPTY;
    tick = abort_mask = waited = injected_busoff_tick = 0u;
    on_state_read = critical_exit_hook = NULL;
    canbus_device_t *dev = &app.board.canbus;
    dev->initialized = true;
    dev->started = true;
    dev->notification_active = true;
    bus_not_free = results_held = false;
    ams_can_tx_scheduler_init(&dev->tx_scheduler);
    return dev;
}

static void publish(canbus_tx_build_kind_t kind, unsigned count, uint32_t request)
{
    canbus_device_t *dev = &app.board.canbus;
    uint32_t gen = canbus_tx_next_generation(dev);
    uint16_t tag = (kind == CANBUS_TX_BUILD_CRITICAL) ?
        CANBUS_TX_TAG_CHARGER_SHUTDOWN : CANBUS_TX_TAG_NONE;
    CHECK(canbus_tx_build_begin(dev, kind, gen, tick, tag) == HAL_OK);
    dev->tx_builder.request_id = request;
    for(unsigned i = 0u; i < count; i++)
    {
        uint8_t bytes[8] = {(uint8_t)gen, (uint8_t)i, 2u, 3u, 4u, 5u, 6u, 7u};
        uint32_t id = (kind == CANBUS_TX_BUILD_CRITICAL) ? CCS_CANBUS_ID :
            ((kind == CANBUS_TX_BUILD_PROTECTED) ? 0x680u : 0x690u) + i;
        CHECK(canbus_tx_build_append(dev,
            kind == CANBUS_TX_BUILD_CRITICAL ? CAN_ID_EXT : CAN_ID_STD,
            id, bytes) == HAL_OK);
    }
    CHECK(canbus_tx_build_commit(dev,
        kind == CANBUS_TX_BUILD_PROTECTED ? count : 0u) == HAL_OK);
}

static void test_coalesced_completions(void)
{
    canbus_device_t *dev = reset();
    publish(CANBUS_TX_BUILD_DETAIL, 6u, 0u);
    finish(0u, CAN_TSR_TXOK0);
    finish(1u, CAN_TSR_TXOK0);
    /* Task pumping before the pending IRQ must not reuse either mailbox. */
    canbus_tx_kick(dev);
    CHECK(dev->tx_mailbox_meta[0].token.frame_index == 0u);
    CHECK(dev->tx_mailbox_meta[1].token.frame_index == 1u);
    CHECK(dev->tx_hal_load_error_count == 0u);
    CHECK(dev->tx_scheduler.detail[dev->tx_scheduler.active_slot].state[3] == AMS_CAN_TX_FRAME_PENDING);
    canbus_irq_handler();
    CHECK(dev->tx_complete_count == 2u);
    CHECK(dev->tx_mailbox_meta[0].token.frame_index == 3u);
    CHECK(dev->tx_mailbox_meta[1].token.frame_index == 4u);
    CHECK(dev->tx_scheduler.detail[dev->tx_scheduler.active_slot].state[0] == AMS_CAN_TX_FRAME_COMPLETE);
    CHECK(dev->tx_scheduler.detail[dev->tx_scheduler.active_slot].state[1] == AMS_CAN_TX_FRAME_COMPLETE);
    CHECK(dev->tx_scheduler.detail[dev->tx_scheduler.active_slot].state[3] == AMS_CAN_TX_FRAME_LOADED);
    CHECK(dev->tx_mailbox_meta[2].token.frame_index == 2u);
    CHECK(dev->tx_scheduler.detail[dev->tx_scheduler.active_slot].state[2] == AMS_CAN_TX_FRAME_LOADED);
    CHECK(dev->tx_unexpected_callback_count == 0u);
}

static void finish_during_load(void) { finish(0u, CAN_TSR_TXOK0); }

static void test_completion_during_task_load(void)
{
    canbus_device_t *dev = reset();
    regs.TSR = CAN_TSR_TME0;
    publish(CANBUS_TX_BUILD_DETAIL, 4u, 0u);
    regs.TSR = CAN_TSR_TME1 | CAN_TSR_TME2;
    on_state_read = finish_during_load;
    canbus_tx_kick(dev);
    CHECK(dev->tx_mailbox_meta[0].token.frame_index == 0u);
    CHECK(dev->tx_mailbox_meta[1].token.frame_index == 1u);
    CHECK((regs.TSR & CAN_TSR_RQCP0) != 0u);
    CHECK(regs.sTxMailBox[1].TIR == ((0x691u << CAN_TI0R_STID_Pos) | CAN_TI0R_TXRQ));
    CHECK(regs.sTxMailBox[1].TDLR == 0x03020101u);
    CHECK(regs.sTxMailBox[1].TDHR == 0x07060504u);
    canbus_irq_handler();
    CHECK(dev->tx_complete_count == 1u);
    CHECK(dev->tx_mailbox_meta[0].token.frame_index == 3u);
}

static void test_terminal_error_settles_owner(void)
{
    canbus_device_t *dev = reset();
    publish(CANBUS_TX_BUILD_DETAIL, 4u, 0u);
    finish(0u, CAN_TSR_TERR0);
    canbus_irq_handler();
    CHECK(dev->tx_scheduler.detail[dev->tx_scheduler.active_slot].state[0] == AMS_CAN_TX_FRAME_DISCARDED);
    CHECK(dev->tx_mailbox_meta[0].token.frame_index == 3u);
    CHECK(dev->tx_complete_count == 0u);
}

static void test_rx_irq_respects_masked_tx_transaction(void)
{
    canbus_device_t *dev = reset();
    ams_can_tx_frame_t f = {0};
    f.id = 0x690u; f.dlc = 8u; f.tx_class = AMS_CAN_TX_CLASS_DETAIL;
    CHECK(ams_can_tx_publish_detail(&dev->tx_scheduler, 1u, tick, &f, 1u));
    canbus_tx_hold_results(dev, true);
    canbus_irq_handler();
    CHECK(dev->tx_results_held);
    canbus_tx_hold_results(dev, false);
    CHECK(dev->tx_mailbox_meta[0].state == CANBUS_TX_MB_FREE);
    CHECK(dev->tx_scheduler.detail[dev->tx_scheduler.active_slot].state[0] == AMS_CAN_TX_FRAME_PENDING);
}

static void test_busoff_settlement_and_freshness(void)
{
    canbus_device_t *dev = reset();
    publish(CANBUS_TX_BUILD_CRITICAL, 1u, 41u);
    publish(CANBUS_TX_BUILD_PROTECTED, 8u, 0u);
    regs.ESR = CAN_ESR_BOFF;
    regs.MSR = CAN_MSR_ERRI;
    canbus_irq_handler();
    regs.MSR &= ~CAN_MSR_ERRI;
    canbus_irq_handler();
    CHECK(dev->tx_phase != CANBUS_TX_RUNNING);
    CHECK(abort_mask == 7u);
    canbus_poll_errors(dev, &app);
    CHECK(app.can_busoff_count == 1u);
    CHECK(dev->tx_scheduler.controller_epoch == 1u);
    CHECK(can_state() == CAN_BUS_OFF);
    for(unsigned i = 0u; i < 3u; i++) canbus_poll_errors(dev, &app);
    CHECK(app.can_recover_count == 0u);
    CHECK(app.can_busoff_count == 1u);
    regs.ESR = 0u;
    canbus_poll_errors(dev, &app); /* BOFF clear alone is insufficient. */
    CHECK(app.can_recover_count == 0u);
    for(unsigned i = 0u; i < 3u; i++) finish(i, 0u);
    canbus_poll_errors(dev, &app); /* Unretired RQCP must also block reset. */
    CHECK(dev->tx_scheduler.controller_epoch == 1u);
    canbus_irq_handler();
    canbus_poll_errors(dev, &app);
    CHECK(app.can_recover_count == 1u);
    CHECK(dev->tx_scheduler.controller_epoch == 2u);
    CHECK(dev->tx_phase != CANBUS_TX_RUNNING && dev->tx_phase == CANBUS_TX_REFRESH);
    CHECK(!dev->tx_scheduler.critical_active.valid);
    CHECK(!dev->tx_scheduler.protected_active.valid);
    canbus_tx_kick(dev);
    CHECK(dev->tx_mailbox_meta[0].state == CANBUS_TX_MB_FREE);
    publish(CANBUS_TX_BUILD_CRITICAL, 1u, 42u);
    publish(CANBUS_TX_BUILD_PROTECTED, 8u, 0u);
    CHECK(dev->tx_mailbox_meta[0].state == CANBUS_TX_MB_FREE);
    canbus_tx_resume_after_refresh(dev);
    CHECK(dev->tx_phase == CANBUS_TX_RUNNING);
    CHECK(dev->tx_mailbox_meta[0].request_id == 42u);
    CHECK(regs.sTxMailBox[0].TIR ==
        (((uint32_t)CCS_CANBUS_ID << CAN_TI0R_EXID_Pos) | CAN_ID_EXT | CAN_TI0R_TXRQ));
}

static void test_busoff_recovery_counts_once(void)
{
    canbus_device_t *dev = reset();
    for(unsigned n = 1u; n <= 3u; n++)
    {
        regs.ESR = CAN_ESR_BOFF;
        regs.MSR = CAN_MSR_ERRI;
        canbus_irq_handler();
        regs.MSR &= ~CAN_MSR_ERRI;
        canbus_poll_errors(dev, &app);
        CHECK(app.can_busoff_count == n);
        regs.ESR = 0u;
        canbus_poll_errors(dev, &app);
        CHECK(app.can_recover_count == n);
        CHECK(!dev->tx_latched_inhibit);
        tick += AMS_CAN_BUSOFF_SAME_OUTAGE_MS;
    }
    CHECK(!dev->tx_latched_inhibit && !app.can_busoff_hard_fault_latched);
    for(unsigned i = 0u; i < 5u; i++) canbus_poll_errors(dev, &app);
    CHECK(app.can_recover_count == 3u);
    CHECK(dev->busoff_window_count == 3u);
    canbus_tx_resume_after_refresh(dev);
    CHECK(dev->tx_phase == CANBUS_TX_RUNNING);
}

/* At the end of the critical section that marks the stale mailboxes, before any
 * higher-priority task can run, the abort is already written. */
static void abort_is_written(void) { CHECK(abort_mask == CAN_TX_MAILBOX0); }

static void test_stale_abort_leaves_no_gap(void)
{
    canbus_device_t *dev = reset();
    publish(CANBUS_TX_BUILD_PROTECTED, 1u, 0u);
    CHECK(dev->tx_mailbox_meta[0].state == CANBUS_TX_MB_LOADED);
    dev->tx_scheduler.protected_active.stale = true;
    abort_mask = 0u;
    critical_exit_hook = abort_is_written;
    canbus_tx_abort_stale(dev);
    CHECK(critical_exit_hook == NULL && abort_mask == CAN_TX_MAILBOX0);
}

static void inject_physical_equivalent_busoff_without_sticky_hw(void)
{
    canbus_device_t *dev = &app.board.canbus;
    canbus_record_busoff_event(dev, &app, injected_busoff_tick,
                               (uint8_t)app.state);
}

static void test_clustered_busoff_events_are_preserved(void)
{
    canbus_device_t *dev = reset();
    app.state = STATE_DISCARGE;
    dev->started = true;
    dev->notification_active = true;
    tick = 1000u;

    /* A shorted pair: every retry drops off again. All events are counted, but
     * it is one outage, judged by the delivery timeouts from its start. */
    for(uint32_t at = 1000u; at < 1000u + 3u * AMS_CAN_BUSOFF_REPEAT_WINDOW_MS; at += 100u)
        canbus_record_busoff_event(dev, &app, at, (uint8_t)app.state);
    CHECK(dev->busoff_window_count == 1u);
    CHECK(!dev->tx_latched_inhibit && !app.can_busoff_hard_fault_latched);
    CHECK(app.can_busoff_recovery_active && app.can_busoff_recovery_start_tick == 1000u);

    /* Three separate outages close together. */
    dev = reset();
    app.state = STATE_DISCARGE;
    dev->started = true;
    dev->notification_active = true;
    canbus_record_busoff_event(dev, &app, 1000u, (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app, 1000u + AMS_CAN_BUSOFF_SAME_OUTAGE_MS, (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app, 1000u + 2u * AMS_CAN_BUSOFF_SAME_OUTAGE_MS, (uint8_t)app.state);

    CHECK(dev->busoff_event_sequence == 3u);
    CHECK(dev->busoff_window_count == 3u);
    CHECK(!dev->tx_latched_inhibit);
    CHECK(!app.can_busoff_hard_fault_latched);
    CHECK(app.can_busoff_recovery_start_tick == 1000u);

    canbus_poll_errors(dev, &app);
    CHECK(app.can_busoff_count == 3u);
    CHECK(dev->busoff_event_consumed_sequence == 3u);
}

static void test_busoff_during_pending_recovery_is_preserved(void)
{
    canbus_device_t *dev = reset();
    app.state = STATE_DISCARGE;
    dev->started = true;
    dev->notification_active = true;

    canbus_record_busoff_event(dev, &app, 2000u, (uint8_t)app.state);
    canbus_poll_errors(dev, &app);
    CHECK(app.can_busoff_count == 1u);
    CHECK(app.can_recover_pending);
    CHECK(app.can_busoff_recovery_start_tick == 2000u);

    canbus_record_busoff_event(dev, &app, 2010u, (uint8_t)app.state);
    canbus_poll_errors(dev, &app);
    CHECK(app.can_busoff_count == 2u);
    CHECK(app.can_recover_pending);
    CHECK(app.can_busoff_recovery_start_tick == 2000u);
    CHECK(dev->busoff_event_consumed_sequence == 2u);
}

static void test_busoff_sliding_window_boundary_and_wrap(void)
{
    canbus_device_t *dev = reset();
    app.state = STATE_DISCARGE;
    canbus_record_busoff_event(dev, &app, 100u, (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app, 100u + (AMS_CAN_BUSOFF_REPEAT_WINDOW_MS / 2u), (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app,
        100u + AMS_CAN_BUSOFF_REPEAT_WINDOW_MS, (uint8_t)app.state);
    CHECK(dev->busoff_window_count == 3u);
    CHECK(!dev->tx_latched_inhibit);

    dev = reset();
    app.state = STATE_DISCARGE;
    canbus_record_busoff_event(dev, &app, 100u, (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app, 100u + (AMS_CAN_BUSOFF_REPEAT_WINDOW_MS / 2u), (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app,
        101u + AMS_CAN_BUSOFF_REPEAT_WINDOW_MS, (uint8_t)app.state);
    CHECK(dev->busoff_window_count == 2u);
    CHECK(!dev->tx_latched_inhibit);

    dev = reset();
    app.state = STATE_DISCARGE;
    const uint32_t first = UINT32_MAX - (AMS_CAN_BUSOFF_REPEAT_WINDOW_MS / 4u);
    canbus_record_busoff_event(dev, &app, first, (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app, first + (AMS_CAN_BUSOFF_REPEAT_WINDOW_MS / 2u),
                               (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app,
        first + AMS_CAN_BUSOFF_REPEAT_WINDOW_MS, (uint8_t)app.state);
    CHECK(dev->busoff_window_count == 3u);
    CHECK(!dev->tx_latched_inhibit);
}

static void test_busoff_irq_is_not_double_counted(void)
{
    canbus_device_t *dev = reset();
    app.state = STATE_DISCARGE;
    dev->started = true;
    dev->notification_active = true;
    tick = 3000u;
    regs.MSR = CAN_MSR_ERRI;
    regs.ESR = CAN_ESR_BOFF;
    canbus_irq_handler();
    CHECK(dev->busoff_event_sequence == 1u);

    canbus_irq_handler();
    canbus_irq_handler();
    CHECK(dev->busoff_event_sequence == 1u);

    canbus_poll_errors(dev, &app);
    CHECK(app.can_busoff_count == 1u);
}

static void test_recovery_commit_rejects_new_busoff_sequence(void)
{
    canbus_device_t *dev = reset();
    app.state = STATE_DISCARGE;
    dev->started = true;
    dev->notification_active = true;
    tick = 4000u;

    canbus_record_busoff_event(dev, &app, tick, (uint8_t)app.state);
    canbus_poll_errors(dev, &app);
    CHECK(app.can_busoff_count == 1u);
    CHECK(app.can_recover_pending);

    /* Model ABOM having electrically cleared BOFF before task recovery. A new
     * SCE event arrives at the state-read boundary and also clears quickly, so
     * event sequence rather than a sticky hardware bit must protect commit. */
    regs.ESR = 0u;
    injected_busoff_tick = 4010u;
    on_state_read = inject_physical_equivalent_busoff_without_sticky_hw;
    canbus_poll_errors(dev, &app);

    CHECK(dev->busoff_event_sequence == 2u);
    CHECK(app.can_recover_count == 0u);
    CHECK(app.can_recover_pending);
    CHECK(app.can_busoff_fault);
    CHECK(app.canbus_fault);
    CHECK(dev->tx_phase == CANBUS_TX_SETTLING);
}

static void test_service_recovery_cannot_clear_new_busoff(void)
{
    canbus_device_t *dev = reset();
    app.state = STATE_DISCARGE;
    dev->started = true;
    dev->notification_active = true;
    tick = 5000u;

    canbus_record_busoff_event(dev, &app, 5000u, (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app, 5300u, (uint8_t)app.state);
    canbus_record_busoff_event(dev, &app, 5600u, (uint8_t)app.state);
    CHECK(!dev->tx_latched_inhibit);
    CHECK(dev->busoff_window_count == 3u);

    regs.ESR = 0u;
    injected_busoff_tick = 5900u;
    on_state_read = inject_physical_equivalent_busoff_without_sticky_hw;
    CHECK(canbus_recover(dev, &app) == HAL_BUSY);

    CHECK(dev->busoff_event_sequence == 4u);
    CHECK(!dev->tx_latched_inhibit);
    CHECK(dev->busoff_window_count == 3u);
    CHECK(dev->tx_phase == CANBUS_TX_SETTLING);
}

static void test_post_commit_busoff_survives_service_recovery(void)
{
    canbus_device_t *dev = reset();
    app.state = STATE_DISCARGE;
    dev->started = true;
    dev->notification_active = true;
    tick = 6000u;

    /* Start with a service-resettable administrative TX inhibit. */
    canbus_record_busoff_event(dev, &app, 6000u, (uint8_t)app.state);
    dev->tx_latched_inhibit = true;
    app.can_busoff_hard_fault_latched = true;

    /* Electrical BOFF has cleared and administrative recovery commits. */
    regs.ESR = 0u;
    CHECK(canbus_recover(dev, &app) == HAL_OK);
    CHECK(!dev->tx_latched_inhibit);
    CHECK(!app.can_busoff_fault);
    CHECK(!app.can_recover_pending);
    CHECK(!app.can_busoff_hard_fault_latched);
    CHECK(app.can_authority_refresh_pending);
    CHECK(!app.can_authority_ready);

    /* This models the old race window: a physical BOFF arrives immediately
     * after successful transport settlement. Because application cleanup now
     * committed atomically inside canbus_recover(), there is no later CLI-side
     * clear that can erase the newly asserted event. */
    canbus_record_busoff_event(dev, &app, 6900u, (uint8_t)app.state);
    CHECK(dev->busoff_event_sequence == 2u);
    CHECK(app.can_busoff_fault);
    CHECK(app.canbus_fault);
    CHECK(app.can_busoff_recovery_active);
    CHECK(app.can_busoff_recovery_start_tick == 6900u);
    CHECK(app.can_busoff_recovery_state == (uint8_t)STATE_DISCARGE);
    CHECK(!app.can_authority_ready);
    CHECK(dev->tx_phase != CANBUS_TX_RUNNING);
}

static void test_shutdown_identity_and_supersession(void)
{
    canbus_device_t *dev = reset();
    charger_t *ccs = &app.board.charger;
    ccs->shutdown_request_count = 42u;
    ccs->shutdown_pending = true;
    ccs->shutdown_frames_remaining = 3u;
    dev->tx_generation_counter = 100u;
    publish(CANBUS_TX_BUILD_CRITICAL, 1u, 41u);
    publish(CANBUS_TX_BUILD_CRITICAL, 1u, 42u);
    CHECK((abort_mask & CAN_TX_MAILBOX0) != 0u);
    CHECK(dev->tx_mailbox_meta[0].state == CANBUS_TX_MB_ABORT_REQUESTED);
    finish(0u, CAN_TSR_TXOK0); /* Old completion wins its abort race. */
    canbus_irq_handler();
    CHECK(ccs->shutdown_frames_remaining == 3u);
    CHECK(dev->tx_mailbox_meta[0].token.generation == 102u);
    CHECK(dev->tx_mailbox_meta[0].request_id == 42u);
    finish(0u, CAN_TSR_TXOK0);
    canbus_irq_handler();
    CHECK(ccs->shutdown_frames_remaining == 2u);
}

static ams_can_tx_frame_t make_frame(uint32_t id, ams_can_tx_class_t cls)
{
    ams_can_tx_frame_t f = {0};
    f.id = id; f.dlc = 8u; f.tx_class = cls;
    return f;
}

static void test_interleaved_required_frames(void)
{
    static ams_can_tx_scheduler_t s;
    ams_can_tx_frame_t frames[11];
    const uint16_t ids[11] = {0x680,0x681,0x682,0x683,0x68B,
                             0x684,0x685,0x686,0x687,0x689,0x68A};
    for(unsigned i = 0u; i < 11u; i++)
        frames[i] = make_frame(ids[i], ids[i] <= 0x687 ?
            AMS_CAN_TX_CLASS_PROTECTED_REQUIRED : AMS_CAN_TX_CLASS_PROTECTED_ADVISORY);
    for(unsigned exclude_last = 0u; exclude_last < 2u; exclude_last++)
    {
        ams_can_tx_scheduler_init(&s);
        CHECK(!ams_can_tx_publish_protected(&s, 1u, 0u, frames, 11u, 7u, NULL));
        CHECK(ams_can_tx_publish_protected(&s, 1u, 0u, frames, 11u, 8u, NULL));
        ams_can_tx_token_t tok;
        ams_can_tx_frame_t f;
        while(ams_can_tx_reserve_next(&s, &tok, &f))
        {
            ams_can_tx_mark_loaded(&s, &tok);
            bool done = exclude_last ? (f.id != 0x687u) :
                (f.tx_class == AMS_CAN_TX_CLASS_PROTECTED_REQUIRED);
            if(done) ams_can_tx_mark_complete(&s, &tok, true, 20u);
        }
        CHECK(s.protected_required_complete_count == (exclude_last ? 0u : 1u));
        CHECK(ams_can_tx_publish_protected(&s, 2u, 100u, frames, 11u, 8u, NULL));
        CHECK(s.protected_deadline_miss == exclude_last);
    }
}

static void test_epoch_uses_publication_order(void)
{
    static ams_can_tx_scheduler_t s;
    ams_can_tx_scheduler_init(&s);
    ams_can_tx_frame_t normal = make_frame(1u, AMS_CAN_TX_CLASS_CRITICAL);
    ams_can_tx_frame_t shutdown = make_frame(2u, AMS_CAN_TX_CLASS_CRITICAL);
    ams_can_tx_token_t tok;
    ams_can_tx_frame_t f;
    CHECK(ams_can_tx_publish_critical(&s, 100u, 0u, &normal, 1u));
    CHECK(ams_can_tx_reserve_next(&s, &tok, &f));
    ams_can_tx_mark_loaded(&s, &tok);
    CHECK(ams_can_tx_publish_critical(&s, 1u, 1u, &shutdown, 1u));
    CHECK(ams_can_tx_token_requires_abort(&s, &tok));
    ams_can_tx_controller_epoch_reset(&s);
    CHECK(s.critical_active.frames[0].id == 2u);

    /* A newer disable must also win if the obsolete RESERVED load fails. */
    ams_can_tx_scheduler_init(&s);
    CHECK(ams_can_tx_publish_critical(&s, 100u, 0u, &normal, 1u));
    CHECK(ams_can_tx_reserve_next(&s, &tok, &f));
    CHECK(ams_can_tx_publish_critical(&s, 101u, 1u, &shutdown, 1u));
    ams_can_tx_load_failed(&s, &tok);
    CHECK(s.critical_active.frames[0].id == 2u);
}

static void test_base_survives_tuning_and_full_capacity(void)
{
    static ams_can_tx_scheduler_t s;
    static ams_can_tx_frame_t frames[AMS_CAN_TX_DETAIL_MAX_FRAMES];
    ams_can_tx_scheduler_init(&s);
    for(unsigned i = 0u; i < AMS_CAN_TX_DETAIL_MAX_FRAMES; i++)
        frames[i] = make_frame(0x690u + i, AMS_CAN_TX_CLASS_DETAIL);
    CHECK(ams_can_tx_publish_tuning(&s, 1u, 0u, frames, 1u));
    CHECK(ams_can_tx_publish_detail(&s, 2u, 1u, frames, AMS_CAN_TX_DETAIL_MAX_FRAMES));
    CHECK(ams_can_tx_publish_tuning(&s, 3u, 2u, frames, 1u));
    CHECK(s.detail[s.pending_slot].generation == 2u);
    CHECK(s.detail_tuning_shed == 1u);
    CHECK(s.detail[s.pending_slot].frames[191].id == frames[191].id);
    ams_can_tx_token_t tok;
    ams_can_tx_frame_t f;
    unsigned count = 0u;
    while(ams_can_tx_reserve_next(&s, &tok, &f))
    {
        ams_can_tx_mark_loaded(&s, &tok);
        ams_can_tx_mark_complete(&s, &tok, true, 3u);
        CHECK(++count <= 193u);
    }
    CHECK(count == 193u);
}


static void inject_sce_busoff_after_poll_snapshot(void)
{
    regs.MSR |= CAN_MSR_ERRI;
    regs.ESR |= CAN_ESR_BOFF;
    canbus_irq_handler();
}

static void test_sce_after_poll_snapshot_is_not_synthesized_twice(void)
{
    canbus_device_t *dev = reset();
    app.state = STATE_DISCARGE;
    dev->started = true;
    dev->notification_active = true;
    tick = 7000u;

    /* Model a genuine SCE interrupt immediately after the CAN task's initial
     * protected snapshot. Physical target identity must come only from SCE;
     * the task's later hardware-BOFF observation must not invent event #2. */
    critical_exit_hook = inject_sce_busoff_after_poll_snapshot;
    canbus_poll_errors(dev, &app);

    CHECK(dev->busoff_event_sequence == 1u);
    CHECK(dev->busoff_event_consumed_sequence == 0u);
    CHECK(app.can_busoff_count == 0u);
    CHECK(dev->busoff_window_count == 1u);
    CHECK(!dev->tx_latched_inhibit);

    /* The next 10 Hz poll consumes exactly that preserved SCE event. */
    canbus_poll_errors(dev, &app);
    CHECK(dev->busoff_event_sequence == 1u);
    CHECK(dev->busoff_event_consumed_sequence == 1u);
    CHECK(app.can_busoff_count == 1u);
    CHECK(dev->busoff_window_count == 1u);
    CHECK(!dev->tx_latched_inhibit);
}


static void increment_hal_load_error_after_poll_snapshot(void)
{
    canbus_device_t *dev = &app.board.canbus;
    if(dev->tx_hal_load_error_count != UINT32_MAX)
    {
        dev->tx_hal_load_error_count++;
    }
}

static void test_isr_diagnostic_watermark_preserves_post_snapshot_increment(void)
{
    canbus_device_t *dev = reset();
    dev->started = true;
    dev->notification_active = true;
    tick = 8000u;

    dev->tx_hal_load_error_count = 1u;
    critical_exit_hook = increment_hal_load_error_after_poll_snapshot;
    canbus_poll_errors(dev, &app);

    CHECK(dev->tx_hal_load_error_count == 2u);
    CHECK(dev->tx_hal_load_error_reported == 1u);
    CHECK(app.can_error_count == 1u);

    canbus_poll_errors(dev, &app);
    CHECK(dev->tx_hal_load_error_reported == 2u);
    CHECK(app.can_error_count == 2u);
}

static void test_irq_order_and_error_settlement(void)
{
    canbus_device_t *dev = reset();
    app.state = STATE_DISCARGE;
    regs.IER |= CAN_IT_BUSOFF | CAN_IT_ERROR;
    regs.MSR = CAN_MSR_ERRI;
    regs.ESR = CAN_ESR_BOFF;
    canbus_irq_handler(); /* TX or RX delivered first. */
    canbus_irq_handler(); /* Delayed SCE vector. */
    CHECK(dev->busoff_event_sequence == 1u && (regs.IER & CAN_IT_ERROR));
    canbus_poll_errors(dev, &app);
    regs.ESR = 0u;
    canbus_poll_errors(dev, &app);
    CHECK(app.can_busoff_count == 1u && dev->tx_phase == CANBUS_TX_REFRESH);
    canbus_tx_resume_after_refresh(dev);
    CHECK(dev->tx_phase == CANBUS_TX_RUNNING);

    dev = reset();
    ams_can_tx_frame_t frame = {.tx_class = AMS_CAN_TX_CLASS_PROTECTED_REQUIRED};
    canbus_note_hal_load_error_locked(dev, &frame);
    dev->error_isr_code = HAL_CAN_ERROR_TX_TERR0;
    dev->error_isr_pending = true;
    canbus_poll_errors(dev, &app);
    CHECK(dev->tx_phase == CANBUS_TX_REFRESH && !app.can_authority_ready);
    canbus_tx_resume_after_refresh(dev);
    CHECK(dev->tx_phase == CANBUS_TX_RUNNING);
}

static void test_stalled_mailbox_abort(void)
{
    canbus_device_t *dev = reset();
    tick = UINT32_MAX - 100u;
    publish(CANBUS_TX_BUILD_DETAIL, 1u, 0u);
    tick += AMS_CAN_ECU_HEARTBEAT_TIMEOUT_MS - 1u;
    canbus_poll_errors(dev, &app);
    CHECK(dev->tx_phase == CANBUS_TX_RUNNING);
    tick++;
    canbus_poll_errors(dev, &app);
    CHECK(dev->tx_phase == CANBUS_TX_SETTLING && dev->tx_stall_count == 1u);
    CHECK(abort_mask == 7u); /* The poll clears out all three. */
    CHECK(app.canbus_fault && !app.can_authority_ready);
    tick += AMS_CAN_DISCHARGE_BUSOFF_HARD_FAULT_MS;
    canbus_poll_errors(dev, &app);
    /* Stuck for 2 s: BMS_OK is latched off, but the bus is still tried. */
    CHECK(app.can_busoff_hard_fault_latched && !app.can_authority_ready);
    CHECK(dev->tx_phase == CANBUS_TX_SETTLING && dev->tx_settlement_timeout_count == 1u);
    finish(0u, 0u);
    canbus_irq_handler();
    canbus_poll_errors(dev, &app);
    CHECK(dev->tx_phase == CANBUS_TX_REFRESH && !app.can_recover_pending);
    publish(CANBUS_TX_BUILD_DETAIL, 1u, 0u);
    canbus_tx_resume_after_refresh(dev);
    CHECK(dev->tx_phase == CANBUS_TX_RUNNING && (regs.sTxMailBox[0].TIR & CAN_TI0R_TXRQ));
    CHECK(app.can_busoff_hard_fault_latched);
    CHECK(dev->tx_settlement_timeout_count == 1u);
}

static void test_failed_start_is_retried(void)
{
    canbus_device_t *dev = reset();
    regs.IER = 0u;
    regs.MSR = CAN_MSR_INAK;
    bus_not_free = true;
    CHECK(canbus_device_init(dev) == HAL_ERROR && !dev->started);
    app.canbus_fault = app.can_recover_pending = true; /* as canbus_task_fn */
    for(tick = 0u; tick < 5000u; tick += 100u)
    {
        canbus_poll_errors(dev, &app);
        CHECK(!dev->started && app.can_recover_pending && !app.can_authority_ready);
    }
    bus_not_free = false;
    regs.MSR = 0u;
    canbus_poll_errors(dev, &app);
    CHECK(dev->started && dev->notification_active && dev->init_status == HAL_OK);
    CHECK((regs.IER & CAN_IT_BUSOFF) && (regs.IER & CAN_IT_RX_FIFO0_MSG_PENDING));
    CHECK(dev->tx_phase == CANBUS_TX_REFRESH);
    CHECK(!app.can_recover_pending && !app.canbus_fault && !app.can_busoff_hard_fault_latched);
    canbus_tx_resume_after_refresh(dev);
    CHECK(dev->tx_phase == CANBUS_TX_RUNNING);
}

static void test_random_irq_order(void)
{
    uint32_t seed = 0x26cafeu;
    for(unsigned trial = 0u; trial < 512u; ++trial)
    {
        canbus_device_t *dev = reset();
        regs.IER |= CAN_IT_BUSOFF | CAN_IT_ERROR;
        app.state = STATE_DISCARGE;
        publish(CANBUS_TX_BUILD_DETAIL, 6u, 0u);
        seed = seed * 1664525u + 1013904223u;
        unsigned start = (seed >> 8u) % 3u;
        unsigned before = (seed >> 12u) % 4u;
        for(unsigned n = 0u; n < before; ++n)
            finish((start + n) % 3u, CAN_TSR_TXOK0);
        regs.MSR |= CAN_MSR_ERRI;
        regs.ESR = (seed & 1u) ? CAN_ESR_BOFF : 0u;
        canbus_irq_handler();
        CHECK(dev->busoff_event_sequence == 1u && dev->tx_complete_count == before);
        CHECK(dev->tx_phase == CANBUS_TX_SETTLING);
        canbus_poll_errors(dev, &app);
        regs.ESR = 0u;
        for(unsigned n = before; n < 3u; ++n)
        {
            finish((start + n) % 3u, (seed & (2u << n)) ? CAN_TSR_TXOK0 : 0u);
            if(seed & (16u << n)) canbus_irq_handler();
        }
        canbus_irq_handler();
        canbus_poll_errors(dev, &app);
        CHECK(dev->tx_phase == CANBUS_TX_REFRESH && dev->tx_scheduler.controller_epoch == 2u);
        CHECK(dev->tx_complete_count + dev->tx_abort_complete_count == 3u);
        CHECK(dev->tx_unexpected_callback_count == 0u && app.can_busoff_count == 1u);
    }
}

int main(void)
{
    test_random_irq_order();
    test_irq_order_and_error_settlement();
    test_stalled_mailbox_abort();
    test_failed_start_is_retried();
    test_interleaved_required_frames();
    test_epoch_uses_publication_order();
    test_base_survives_tuning_and_full_capacity();
    test_coalesced_completions();
    test_completion_during_task_load();
    test_terminal_error_settles_owner();
    test_rx_irq_respects_masked_tx_transaction();
    test_busoff_settlement_and_freshness();
    test_busoff_recovery_counts_once();
    test_stale_abort_leaves_no_gap();
    test_clustered_busoff_events_are_preserved();
    test_busoff_during_pending_recovery_is_preserved();
    test_busoff_sliding_window_boundary_and_wrap();
    test_busoff_irq_is_not_double_counted();
    test_sce_after_poll_snapshot_is_not_synthesized_twice();
    test_isr_diagnostic_watermark_preserves_post_snapshot_increment();
    test_recovery_commit_rejects_new_busoff_sequence();
    test_service_recovery_cannot_clear_new_busoff();
    test_post_commit_busoff_survives_service_recovery();
    test_shutdown_identity_and_supersession();
    puts("PASS 23 focused CAN scheduler/transport regressions");
    return 0;
}
