/*
 * ams_problem_log.c
 * Author: Mahad Faisal* (2026)
 */
#include "logic/faults/ams_problem_log.h"
#include "can/generated/ams_ecu_messages.h"

void ams_status_reason_encode(const ams_status_reason_t *r, uint8_t sequence, uint8_t payload[8])
{
    const can_log_blockers_t m = {
        .bms_ok = (r->flags & AMS_STATUS_REASON_BMS_OK) != 0u,
        .limit_held = (r->flags & AMS_STATUS_REASON_LIMIT_HELD) != 0u,
        .backup_limit = (r->flags & AMS_STATUS_REASON_LIMIT_BACKUP) != 0u,
        .test_relaxed = (r->flags & AMS_STATUS_REASON_RELAXED) != 0u,
        .sequence = sequence,
        .blockers = r->blockers,
        .limit_reason = r->limit_reason,
        .segment = r->segment,
        .place = r->place,
        .index = r->index,
        .detail = r->detail };
    can_log_blockers_pack(&m, payload);
}

static uint8_t step_u8(uint32_t now, uint32_t last, uint32_t most)
{
    const uint32_t step = (uint32_t)(now - last);
    return (uint8_t)((step > most) ? most : step);
}

void ams_noise_encode(const ams_noise_count_t *now, const ams_noise_count_t *last,
                      uint8_t sequence, uint8_t payload[8])
{
    _Static_assert(AMS_NOISE_CHIPS == 4u, "log_noise has bad_replies_1 to 4");
    const can_log_noise_t m = {
        .bus_offs = step_u8(now->bus_off, last->bus_off, 15u),
        .sequence = sequence,
        .bad_replies_1 = step_u8(now->bad_reply[0], last->bad_reply[0], 255u),
        .bad_replies_2 = step_u8(now->bad_reply[1], last->bad_reply[1], 255u),
        .bad_replies_3 = step_u8(now->bad_reply[2], last->bad_reply[2], 255u),
        .bad_replies_4 = step_u8(now->bad_reply[3], last->bad_reply[3], 255u),
        .spi_errors = step_u8(now->spi_error, last->spi_error, 255u),
        .bad_current = step_u8(now->rejected_current, last->rejected_current, 255u),
        .changed_register = now->reg_changed,
        .brownout_level = now->brownout_code };
    can_log_noise_pack(&m, payload);
}

void ams_supply_encode(const ams_supply_t *s, uint8_t page, uint8_t sequence, uint8_t payload[8])
{
    /* The pages have different fields: page 0 to 3 a cell chip, page 4 the processor. */
    const can_log_supply_t m = {
        .page = page,
        .sequence = sequence,
        .valid = s->valid,
        .from_start = s->from_start,
        .reset_reason = s->reset_reason,
        .supply = s->supply_mv,
        .temp = s->temp_deci_c,
        .digital_supply = s->digital_mv,
        .dips = s->dips };
    can_log_supply_pack(&m, payload);
}
