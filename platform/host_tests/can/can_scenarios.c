/* What platform/can promises. The same file runs with the fake controller of a PC and, as ARM
 * code with the real can_f7.c, in an emulated chip. can_scenario(i) returns 0, or the line that
 * is wrong. Author: Mahad Faisal* (2026) */
#include "platform/can/can_tx.h"
#include "bus.h"

#define CHECK(x) do { if(!(x)) return __LINE__; } while(0)

static const can_filter_t some[] = {
    CAN_FILTER_EXT(0u, 0x18FF50E5u),
    CAN_FILTER_LIST(0u, 0x680u, 0x681u, 0x0A5u, 0x0ACu),
    CAN_FILTER_RANGE(1u, 0x680u, 0x780u),
};
static const can_config_t one_try = { .kbps = 1000u, .filter = some, .filters = 3u,
    .send_events = true, .receive_events = 3u, .bus_off_events = true, .error_events = true };
static const can_config_t retry = { .kbps = 250u, .retry = true, .filter = some, .filters = 3u,
    .send_events = true, .receive_events = 1u, .bus_off_events = true };
static const can_config_t polled = { .kbps = 500u, .filter = some, .filters = 3u };
static const can_frame_t torque = { .id = 0x0C0u, .data = {1u, 2u, 3u, 4u, 5u, 6u, 7u, 0x88u}, .dlc = 8u };
static const can_frame_t status = { .id = 0x680u, .data = {8u, 7u, 6u, 5u, 4u, 3u, 2u, 1u}, .dlc = 8u };

static bool same(const can_frame_t *a, const can_frame_t *b)
{
    for(unsigned i = 0u; i < a->dlc && i < 8u; i++) if(a->data[i] != b->data[i]) return false;
    return a->id == b->id && a->dlc == b->dlc && a->ext == b->ext && a->remote == b->remote;
}
static bool begin(const can_config_t *c)
{
    can_done_t done[CAN_MAILBOXES]; unsigned n;
    bus_reset();
    const bool ok = can_tx_restart(c, done, &n);        /* also empties can_tx of the test before */
    return ok && can_state() == CAN_ON_BUS && can_busy() == 0u && can_tx_waiting() == 0u;
}

static int joins_when_the_bus_is_free(void)
{
    bus_reset(); bus_blocked(true);
    CHECK(can_start(&one_try));
    CHECK(can_state() == CAN_JOINING);
    bus_blocked(false);
    CHECK(can_state() == CAN_ON_BUS);
    CHECK(!bus_interrupt());
    return 0;
}
static int refuses_impossible_settings(void)
{
    can_config_t c = one_try;
    bus_reset();
    c.kbps = 0u; CHECK(!can_start(&c));
    c.kbps = 700u; CHECK(!can_start(&c));
    c.kbps = 1000u; c.filters = 15u; CHECK(!can_start(&c));
    CHECK(!can_start(0));
    c.filters = 0u; c.filter = 0; CHECK(can_start(&c));
    return 0;
}
static int sends_what_it_is_given(void)
{
    can_frame_t f;
    CHECK(begin(&one_try));
    CHECK(can_send(0u, &torque));
    bus_mailbox(0u, &f); CHECK(same(&torque, &f)); CHECK(bus_wants() == 1u);
    const can_frame_t charger = { .id = 0x1806E5F4u, .data = {1u, 2u, 3u}, .dlc = 3u, .ext = true };
    CHECK(can_send(1u, &charger)); bus_mailbox(1u, &f); CHECK(same(&charger, &f));
    const can_frame_t ask = { .id = 0x7FFu, .dlc = 0u, .remote = true };
    CHECK(can_send(2u, &ask)); bus_mailbox(2u, &f); CHECK(same(&ask, &f));
    CHECK(bus_wants() == 7u && can_busy() == 7u);
    return 0;
}
static int refuses_more_than_eight_bytes_and_a_fourth_mailbox(void)
{
    can_frame_t f = torque; f.dlc = 9u;
    CHECK(begin(&one_try));
    CHECK(!can_send(0u, &f)); CHECK(!can_send(3u, &torque)); CHECK(bus_wants() == 0u);
    return 0;
}
static int a_mailbox_is_used_until_its_result_is_read(void)
{
    CHECK(begin(&one_try));
    CHECK(can_send(0u, &torque)); CHECK(!can_send(0u, &status));
    bus_end(0u, BUS_SENT);
    CHECK(can_busy() == 1u); CHECK(!can_send(0u, &status));
    CHECK(can_events().sent == 1u);
    CHECK(can_busy() == 0u); CHECK(can_send(0u, &status));
    return 0;
}
static int each_result_comes_once(void)
{
    CHECK(begin(&one_try));
    CHECK(can_send(0u, &torque) && can_send(1u, &torque) && can_send(2u, &torque));
    bus_end(0u, BUS_SENT); bus_end(1u, BUS_LOST); bus_end(2u, BUS_FAILED);
    CHECK(bus_interrupt());
    can_events_t e = can_events();
    CHECK(e.sent == 1u && e.lost == 2u && e.failed == 4u && e.cancelled == 0u);
    CHECK(!bus_interrupt());
    e = can_events(); CHECK((e.sent | e.lost | e.failed | e.cancelled) == 0u);
    return 0;
}
static int retries_until_it_is_through(void)
{
    CHECK(begin(&retry));
    CHECK(can_send(0u, &torque));
    bus_end(0u, BUS_LOST); bus_end(0u, BUS_FAILED);
    CHECK(bus_wants() == 1u); CHECK(!bus_interrupt());
    bus_end(0u, BUS_SENT); CHECK(can_events().sent == 1u);
    return 0;
}
static int cancels(void)
{
    CHECK(begin(&one_try));
    CHECK(can_send(0u, &torque) && can_send(1u, &status) && can_send(2u, &torque));
    can_cancel(5u);
    CHECK(bus_wants() == 2u);
    const can_events_t e = can_events(); CHECK(e.cancelled == 5u && e.sent == 0u);
    return 0;
}
static int a_cancel_does_not_hide_that_it_was_sent(void)
{
    CHECK(begin(&one_try));
    CHECK(can_send(0u, &torque)); bus_end(0u, BUS_SENT); can_cancel(1u);
    CHECK(can_events().sent == 1u);
    CHECK(can_send(1u, &torque)); bus_talking(1u); can_cancel(2u);
    CHECK(can_busy() == 2u); bus_end(1u, BUS_SENT); CHECK(can_events().sent == 2u);
    return 0;
}
static int receives(void)
{
    can_frame_t f, g = status;
    CHECK(begin(&one_try)); CHECK(!can_receive(0u, &f)); CHECK(can_events().waiting == 0u);
    bus_frame(&status); g.data[0] = 99u; bus_frame(&g);
    CHECK(bus_interrupt()); CHECK(can_events().waiting == 1u);
    CHECK(can_receive(0u, &f) && same(&f, &status)); CHECK(can_receive(0u, &f) && same(&f, &g));
    CHECK(!can_receive(0u, &f)); CHECK(!bus_interrupt());
    g.dlc = 15u; bus_frame(&g); CHECK(can_receive(0u, &f) && f.dlc == 8u);
    CHECK(!can_receive(2u, &f));
    return 0;
}
static int the_filters_sort(void)
{
    can_frame_t f, g = status;
    CHECK(begin(&one_try));
    g.id = 0x6B2u; bus_frame(&g); CHECK(can_events().waiting == 2u && can_receive(1u, &f) && f.id == 0x6B2u);
    g.id = 0x0ACu; bus_frame(&g); CHECK(can_events().waiting == 1u && can_receive(0u, &f) && f.id == 0x0ACu);
    g.id = 0x0ABu; bus_frame(&g); g.id = 0x780u; bus_frame(&g); g.id = 0x67Fu; bus_frame(&g);
    g.id = 0x680u; g.remote = true; bus_frame(&g); g.remote = false; g.ext = true; bus_frame(&g);
    CHECK(can_events().waiting == 0u);
    g.id = 0x18FF50E5u; bus_frame(&g); CHECK(can_receive(0u, &f) && f.ext && f.id == 0x18FF50E5u);
    g.remote = true; bus_frame(&g); CHECK(can_events().waiting == 0u);
    return 0;
}
static int counts_a_message_that_was_too_much(void)
{
    can_frame_t f;
    CHECK(begin(&one_try));
    for(unsigned i = 0u; i < 4u; i++) bus_frame(&status);
    CHECK(can_events().overrun == 1u); CHECK(can_events().overrun == 0u);
    for(unsigned i = 0u; i < 3u; i++) CHECK(can_receive(0u, &f));
    CHECK(!can_receive(0u, &f)); CHECK(!bus_interrupt());
    return 0;
}
/* ST's HAL_CAN_GetRxMessage() erases the flag here. */
static int reading_does_not_erase_an_overrun(void)
{
    can_frame_t f;
    CHECK(begin(&one_try));
    for(unsigned i = 0u; i < 3u; i++) bus_frame(&status);
    CHECK(can_events().overrun == 0u);
    bus_frame_late(&status); CHECK(can_receive(0u, &f));
    CHECK(bus_interrupt()); CHECK(can_events().overrun == 1u);
    return 0;
}
static int holds_results_back(void)
{
    CHECK(begin(&one_try));
    can_hold_results(true); CHECK(can_send(0u, &torque)); bus_end(0u, BUS_SENT);
    CHECK(!bus_interrupt()); CHECK(can_events().sent == 0u); CHECK(can_busy() == 1u);
    bus_frame(&status); CHECK(can_events().waiting == 1u);
    can_hold_results(false); CHECK(bus_interrupt()); CHECK(can_events().sent == 1u);
    can_hold_results(true); CHECK(can_start(&one_try)); CHECK(can_send(0u, &torque));
    bus_end(0u, BUS_SENT); CHECK(can_events().sent == 1u);      /* a start ends the holding */
    return 0;
}
static int reports_bus_off_and_comes_back(void)
{
    CHECK(begin(&one_try));
    bus_off(true); CHECK(can_state() == CAN_BUS_OFF); CHECK(bus_interrupt());
    CHECK(can_events().error); CHECK(can_bus_errors().bus_off);
    CHECK(!bus_interrupt()); CHECK(!can_events().error);
    bus_off(false); CHECK(can_state() == CAN_ON_BUS);
    CHECK(begin(&retry)); bus_off(true); CHECK(can_events().error);
    return 0;
}
static int reports_errors_when_asked(void)
{
    CHECK(begin(&one_try));
    bus_errors(3u, 96u, 5u); CHECK(bus_interrupt()); CHECK(can_events().error);
    can_bus_errors_t e = can_bus_errors();
    CHECK(can_error_type() == 3u && e.sending == 96u && e.receiving == 5u && e.warning && !e.passive && !e.bus_off);
    CHECK(can_error_type() == 0u); CHECK(!bus_interrupt());
    bus_errors(6u, 0u, 128u); e = can_bus_errors(); CHECK(can_error_type() == 6u && e.warning && e.passive);
    CHECK(begin(&retry)); bus_errors(3u, 96u, 0u); CHECK(!bus_interrupt());
    return 0;
}
static int without_events_nothing_interrupts(void)
{
    can_frame_t f;
    CHECK(begin(&polled)); CHECK(can_send(0u, &torque)); bus_end(0u, BUS_SENT);
    for(unsigned i = 0u; i < 4u; i++) bus_frame(&status);
    bus_errors(3u, 130u, 0u); bus_off(true);
    CHECK(!bus_interrupt());
    can_hold_results(true); can_hold_results(false); CHECK(!bus_interrupt());
    const can_events_t e = can_events(); CHECK(e.sent == 1u && e.waiting == 1u && e.overrun == 1u);
    CHECK(can_receive(0u, &f));
    CHECK(begin(&retry)); f.id = 0x6B2u; f = status; f.id = 0x6B2u; bus_frame(&f); CHECK(!bus_interrupt());
    return 0;
}
static int a_start_forgets_everything(void)
{
    can_frame_t f;
    CHECK(begin(&one_try));
    CHECK(can_send(0u, &torque) && can_send(1u, &torque)); bus_end(1u, BUS_SENT);
    for(unsigned i = 0u; i < 4u; i++) bus_frame(&status);
    bus_off(true); bus_off(false);
    CHECK(can_start(&retry)); CHECK(bus_wants() == 0u); CHECK(can_busy() == 0u); CHECK(!bus_interrupt());
    const can_events_t e = can_events();
    CHECK((e.sent | e.lost | e.failed | e.cancelled | e.waiting | e.overrun) == 0u && !e.error);
    CHECK(!can_receive(0u, &f)); CHECK(can_send(0u, &torque));
    return 0;
}

static int gives_each_owner_its_result(void)
{
    can_done_t done[CAN_MAILBOXES]; can_events_t e;
    CHECK(begin(&one_try));
    CHECK(!can_tx_send(0u, &torque));
    CHECK(can_tx_send(70u, &torque) && can_tx_send(80u, &status) && can_tx_send(90u, &torque));
    CHECK(!can_tx_send(100u, &torque)); CHECK(can_tx_waiting() == 3u);
    bus_end(1u, BUS_LOST); e = can_events();
    CHECK(can_tx_results(&e, done) == 1u && done[0].tag == 80u && done[0].result == CAN_LOST);
    CHECK(can_tx_send(100u, &status));
    bus_end(0u, BUS_SENT); bus_end(1u, BUS_FAILED); can_tx_cancel(90u); can_tx_cancel(12345u); can_tx_cancel(0u);
    e = can_events(); CHECK(can_tx_results(&e, done) == 3u);
    CHECK(done[0].tag == 70u && done[0].result == CAN_SENT);
    CHECK(done[1].tag == 100u && done[1].result == CAN_FAILED);
    CHECK(done[2].tag == 90u && done[2].result == CAN_CANCELLED);
    CHECK(can_tx_waiting() == 0u && can_tx_strays == 0u);
    return 0;
}
static int a_restart_ends_what_waited(void)
{
    can_done_t done[CAN_MAILBOXES]; can_events_t e; unsigned n = 9u;
    CHECK(begin(&one_try));
    CHECK(can_tx_send(1u, &torque) && can_tx_send(2u, &torque)); bus_end(1u, BUS_SENT);
    CHECK(can_tx_restart(&one_try, done, &n)); CHECK(n == 2u);
    CHECK(done[0].tag == 1u && done[0].result == CAN_UNKNOWN && done[1].tag == 2u && done[1].result == CAN_UNKNOWN);
    CHECK(bus_wants() == 0u && can_tx_waiting() == 0u);
    CHECK(can_tx_send(3u, &status)); bus_end(0u, BUS_SENT); e = can_events();
    CHECK(can_tx_results(&e, done) == 1u && done[0].tag == 3u && done[0].result == CAN_SENT);
    CHECK(can_tx_strays == 0u);
    return 0;
}

int (*const can_scenarios[])(void) = {
    joins_when_the_bus_is_free, refuses_impossible_settings, sends_what_it_is_given,
    refuses_more_than_eight_bytes_and_a_fourth_mailbox, a_mailbox_is_used_until_its_result_is_read,
    each_result_comes_once, retries_until_it_is_through, cancels, a_cancel_does_not_hide_that_it_was_sent,
    receives, the_filters_sort, counts_a_message_that_was_too_much, reading_does_not_erase_an_overrun,
    holds_results_back, reports_bus_off_and_comes_back, reports_errors_when_asked,
    without_events_nothing_interrupts, a_start_forgets_everything, gives_each_owner_its_result,
    a_restart_ends_what_waited,
};
const unsigned can_scenario_count = sizeof(can_scenarios) / sizeof(can_scenarios[0]);
int can_scenario(unsigned i) { return can_scenarios[i](); }
