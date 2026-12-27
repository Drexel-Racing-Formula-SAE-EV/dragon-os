#!/usr/bin/env python3
# Author: Mahad Faisal* (2026)
"""Decode DER26 ECU CAN###.BIN files into portable CSV files.

The primary CSV preserves every raw record.  Additional long-form AMS files are
created for cell voltages, temperatures, snapshot metadata, and ADBMS2950/APM
telemetry so the phased logger stream can be analyzed without custom parsing.

Given an ECU###.CSV file instead, it prints a short summary of the session.
"""
from __future__ import annotations

import argparse
import csv
import json
import struct
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Iterable

sys.path.insert(0, str(Path(__file__).resolve().parent))
from can_list import read, values  # noqa: E402

HEADER_SIZE = 32
RECORD = struct.Struct("<IIIBB8sH")

ID_NAMES = {
    # Historical pre-V4 IDs are retained only so older logs remain decodable.
    0x069: "AMS_LEGACY_PAGED_PRE_V4",
    0x421: "AMS_ESTIMATOR_PRE_V4",
    0x680: "AMS_COMPACT_STATUS",
    0x681: "AMS_COMPACT_ELECTRICAL",
    0x682: "AMS_COMPACT_THERMAL",
    0x683: "AMS_COMPACT_HEALTH",
    0x684: "AMS_POWER_DCL",
    0x685: "AMS_POWER_CCL",
    0x686: "AMS_POWER_SOH",
    0x687: "AMS_POWER_ENVELOPE",
    0x689: "AMS_POWER_STRATEGY",
    0x68A: "AMS_POWER_BINDINGS",
    0x68B: "AMS_CURRENT_SOURCE_DIAG",
    0x68C: "AMS_FAST_CURRENT",
    0x690: "AMS_LOG_HEARTBEAT",
    0x691: "AMS_LOG_FAULT_REASONS",
    0x692: "AMS_LOG_PACK_ELECTRICAL",
    0x693: "AMS_LOG_TEMP_FAN",
    0x694: "AMS_LOG_VOLTAGE_HEALTH",
    0x695: "AMS_LOG_TEMP_HEALTH",
    0x696: "AMS_LOG_CHARGER",
    0x697: "AMS_LOG_CURRENT_DETAIL",
    0x698: "AMS_LOG_6830_LINK",
    0x699: "AMS_LOG_6830_COUNTERS",
    0x69A: "AMS_LOG_2950_LINK",
    0x69B: "AMS_LOG_TASK_HEALTH",
    0x69C: "AMS_LOG_CAN_DIAG",
    0x69D: "AMS_LOG_SAFETY_DIAG",
    0x69E: "AMS_LOG_WATCHDOG_DIAG",
    0x69F: "AMS_LOG_ADBMS_DIAG",
    0x6A0: "AMS_LOG_CELL_DETAIL",
    0x6A1: "AMS_LOG_TEMP_DETAIL",
    0x6A2: "AMS_LOG_VOLTAGE_MASKS",
    0x6A3: "AMS_LOG_TEMP_MASKS_A",
    0x6A4: "AMS_LOG_TEMP_MASKS_B",
    0x6A5: "AMS_LOG_VOLTAGE_PEC",
    0x6A6: "AMS_LOG_CURRENT_ADC",
    0x6A7: "AMS_LOG_CHARGER_DETAIL",
    0x6A8: "AMS_LOG_TEMP_DIAG",
    0x6A9: "AMS_LOG_TEMP_DIAG_A",
    0x6AA: "AMS_LOG_TEMP_DIAG_B",
    0x6AB: "AMS_LOG_VOLTAGE_DIAG",
    0x6AC: "AMS_LOG_RTOS_DIAG",
    0x6AD: "AMS_LOG_SNAPSHOT_META",
    0x6AE: "AMS_LOG_APM_SAMPLE",
    0x6AF: "AMS_LOG_APM_HEALTH",
    0x6B0: "AMS_LOG_APM_RAW",
    0x6B1: "AMS_LEGACY_PAGED_COMPAT_V4",
    0x6B2: "AMS_ESTIMATOR_V4",
    0x6B3: "AMS_LOG_TX_SCHEDULER",
    0x6B4: "AMS_ESTIMATOR_VOLTAGE_COMPARE",
    0x6B5: "AMS_TUNING_EKF_STATE",
    0x6B6: "AMS_TUNING_EKF_MODEL",
    0x6B7: "AMS_TUNING_EKF_COVARIANCE",
    0x6B8: "AMS_TUNING_EKF_SOH",
    0x6B9: "AMS_TUNING_EKF_CONTEXT",
    0x6BA: "AMS_TUNING_SOP_DISCHARGE",
    0x6BB: "AMS_TUNING_SOP_CHARGE",
    0x6BC: "AMS_TUNING_SOP_BINDING",
    0x6BD: "AMS_TUNING_FUSE_STATE",
    0x6BE: "AMS_TUNING_FUSE_LIMIT",
    0x6BF: "AMS_TUNING_META",
    0x6C0: "AMS_TUNING_SOP_META",
    0x6C1: "AMS_CELL_INFO",
    0x6C2: "AMS_CHIP_RESET",
    0x6C3: "AMS_BMS_OK_BLOCKERS",
    0x6C4: "AMS_NOISE",
    0x6C5: "AMS_CRASH",
    0x6C6: "AMS_SUPPLY",
    0x6C7: "AMS_NOISE_SPECTRUM",
    0x6C8: "AMS_TASK",
    0x6C9: "AMS_CAN_ERRORS",
    0x6CA: "AMS_RTOS",
    0x6CB: "AMS_FAULT_SNAPSHOT",
    0x6CC: "AMS_RACE_ENERGY",
    0x6CD: "AMS_RACE_CHARGE",
    0x6F0: "ECU_AMS_DIAG_FEEDBACK",
    0x6F1: "ECU_CRASH",
    # Written by the ECU into its own log. On the bus only from a build with ECU_PI_BROADCAST.
    0x6F2: "ECU_TASK",
    0x6F3: "ECU_CAN_ERRORS",
    0x6F4: "ECU_RTOS",
    0x706: "ECU_ACCELERATION",
    0x707: "ECU_ROTATION",
    # Only logged, the ECU does not use them.
    0x0A8: "CM200_FLUX_ID_IQ",
    0x0AD: "CM200_MODULATION",
}


@dataclass
class SnapshotContext:
    version: int | None = None
    logger_sequence: int | None = None
    phase: int | None = None
    phase_count: int | None = None
    measurement_sequence: int | None = None


# AMS ams_panic_reason_t and ams_watchdog_block_reason_t, in order.
AMS_PANIC_REASONS = (
    "none", "NMI", "hard fault", "memory fault", "bus fault", "usage fault", "Error_Handler",
    "assert", "unexpected interrupt", "scheduler returned", "task not created", "exit called",
    "stack overflow", "out of heap", "FreeRTOS assert", "hard fault test", "bus fault test",
    "mutex not created", "mutex not taken", "mutex not released", "crystal stopped")
AMS_WATCHDOG_REASONS = (
    "none", "not enabled", "panic", "start-up grace", "task stopped", "cell readings old",
    "current old", "temperatures old", "hard fault", "stop-feed test", "watchdog did not start",
    "RTOS damaged (stack, heap or queue)")
AMS_BLOCKERS = (
    "mode", "transition", "CAN recovery", "current policy", "voltage", "voltage old", "current",
    "current old", "temperature", "cell chips", "balance", "heartbeat", "fuse", "charger",
    "AIR feedback", "IMD", "hard fault", "watchdog", "temp stop", "voltage stop", "charge diag")
CRASH_PARTS = ("reason_boot", "stuck_pc", "reset_lr", "number_cfsr", "board_firmware", "uptime_ms",
               "detail")


AMS_RUN_TASKS = ("error", "current", "cell chips", "CAN", "estimator", "fan", "IMD", "AIR",
                 "command line", "idle", "interrupts")
ECU_RUN_TASKS = ("APPS", "BSE", "BPPC", "RTD", "CAN", "error", "cooling", "accelerometer", "dashboard",
                 "logger", "command line", "idle", "CAN receive")
# Mutexes and queues, 0x6CA and 0x6F4. The order of the boards' rtos pages.
ECU_LOCKS = ("adc3", "sd_card")
AMS_LOCKS = ("adbms_spi", "current_window")
ECU_QUEUES = ("torque_command", "raw_can_log", "event_rows", "ams_text", "can_receive")
AMS_QUEUES = ("can_receive", "can_send_log", "cli_lines", "cli_output")
FPU_ERRORS = ("not a number", "division by zero", "too large")
NOISE_VERDICTS = ("unknown", "real", "pickup")


def noise_level_mv(value: int) -> float:
    """Part 3 of 0x6C7: 1 is 0.01 mV, 40 more is ten times as much."""
    return round(0.01 * 10 ** ((value - 1) / 40), 3) if value else 0.0


def noise_words(fields: dict[str, Any], motor_hz: float | None, switching_khz: int | None) -> str:
    """One peak of 0x6C7, with what it can come from."""
    hz = fields["hz"]
    where = f"{hz / 1000:.1f} kHz" if hz >= 1000 else f"{hz} Hz"
    text = f"{where}, {fields['verdict']}, {max(fields['mv_50a'], fields['mv_800a']):.3g} mV"
    if switching_khz and hz >= 1000:
        times = round(hz / (switching_khz * 1000))
        if times in (1, 2) and abs(hz - times * switching_khz * 1000) <= 1000 * times:
            text += f", {'twice ' if times == 2 else ''}the inverter's {switching_khz} kHz"
    if motor_hz and motor_hz > 5:
        times = round(hz / motor_hz)
        if 1 <= times <= 12 and abs(hz - times * motor_hz) <= max(25.0, 0.03 * hz):
            text += f", {times} x the motor's {motor_hz:.0f} Hz"
    return text


def le_i16(data: bytes, offset: int) -> int:
    return int.from_bytes(data[offset:offset + 2], "little", signed=True)


def name_of(names: tuple[str, ...], number: int) -> str:
    return names[number] if number < len(names) else f"number {number}"


def known(value: int, missing: int) -> int | None:
    return None if value == missing else value


NO_I16, NO_U16 = -0x8000, 0xFFFF
# The columns of these messages: the field of can/messages.toml, with the number that means "no value",
# or the number of a byte that is shown whole.
COLUMNS: dict[int, dict[str, Any]] = {
    0x681: {"pack_voltage_0p1V": "pack_voltage", "pack_current_0p1A": "pack_current", "min_cell_mV": "min_cell",
            "max_cell_mV": "max_cell"},
    0x682: {"max_temp_0p1C": "max_temp", "min_temp_0p1C": "min_temp", "avg_temp_0p1C": "avg_temp",
            "max_fan_pct": "max_fan", "flags": 7},
    0x683: {"max_cell_segment": "max_cell_segment", "max_cell_index": "max_cell_index",
            "min_cell_segment": "min_cell_segment", "min_cell_index": "min_cell_index",
            "max_temp_segment": "max_temp_segment", "max_temp_index": "max_temp_index",
            "usable_cell_count": "usable_cells", "usable_temp_count": "usable_temps"},
    0x68B: {"source": "source", "quality": "quality", "physical_boundary_valid": "boundary", "source_epoch": "epoch",
            "sample_sequence": "sequence", "sample_age_ms": "sample_age"},
    0x69D: {"panic_count": "panics", "bms_output_block_count": "blocked_bms_ok", "panic_active": "panic_active",
            "bms_output_inhibit": "bms_inhibited", "balance_inhibit": "balance_inhibited", "bms_ok": "bms_ok",
            "hard_fault": "hard_fault", "task_heartbeat_fault": "task_fault",
            "logger_heartbeat_fault": "log_task_fault"},
    0x69E: {"runtime_enabled": "enabled", "hardware_started": "started", "feeding": "feeding", "feed_count": "feeds",
            "block_count": "blocks", "since_last_feed_0p1s": "since_last_feed"},
    0x6A0: {"segment": "segment", "start_cell": "first_cell", "cell0_mV": ("cell_0", NO_U16),
            "cell1_mV": ("cell_1", NO_U16), "cell2_mV": ("cell_2", NO_U16)},
    0x6A1: {"segment": "segment", "start_sensor": "first_sensor", "temp0_0p1C": ("temp_0", NO_I16),
            "temp1_0p1C": ("temp_1", NO_I16), "temp2_0p1C": ("temp_2", NO_I16)},
    0x6A2: {"segment": "segment", "updated_mask": "updated", "usable_mask": "usable", "stale_mask": "stale"},
    0x6A3: {"segment": "segment", "updated_mask": "updated", "usable_mask": "usable"},
    0x6A4: {"segment": "segment", "stale_mask": "stale", "invalid_mask": "invalid"},
    0x6A5: {"segment": "segment", "pec_mask": "bad_checksum", "pec_count": "bad_cells"},
    0x6A9: {"segment": "segment", "open_mask": "open", "short_mask": "short", "counts_nibbles": 7},
    0x6AA: {"segment": "segment", "jump_mask": "jump", "rate_mask": "fast_rise", "counts_nibbles": 7},
    0x6AB: {"segment": "segment", "voltage_jump_mask": "jump", "voltage_stuck_mask": "stuck",
            "jump_count": "jump_count", "stuck_count": "stuck_count", "flags": 7},
    0x6AD: {"protocol_version": "version", "logger_sequence": "sequence", "phase": "part", "phase_count": "parts",
            "measurement_sequence": "measurement_sequence"},
    0x6AE: {"i1_0p01A": ("current_1", NO_I16), "i2_0p01A": ("current_2", NO_I16), "v1_0p1V": ("voltage_1", NO_U16),
            "v2_0p1V": ("voltage_2", NO_U16)},
    0x6AF: {"flags": 0, "stage": "stage", "reason": "reason", "device_id": "device",
            "conversion_count": "conversions", "age_ms": "age"},
    0x6B0: {"i1_raw": "current_1", "vb1_raw": "voltage_1", "conversion_phase": "phase",
            "calibration_profile": "calibration"},
    0x6B3: {"protected_deadline_miss": "late_protected", "detail_superseded": "replaced_detail",
            "detail_discarded_recovery": "dropped_detail", "protected_superseded": "replaced_protected",
            "tx_suspended": "suspended", "tx_latched_inhibit": "latched_inhibit", "busoff": "bus_off",
            "recover_pending": "recovering", "flags": 7},
    0x6B4: {"active_index": "segment", "raw_valid": "raw_valid", "avg8_valid": "avg8_valid", "iir_valid": "iir_valid",
            "selected_source": "source", "avg8_minus_raw_mV": "avg8_minus_raw", "iir_minus_raw_mV": "iir_minus_raw",
            "measurement_sequence_low16": "sequence"},
    0x6B5: {"segment": "segment", "tuning_sequence": "sequence", "soc_0p01pct": ("charge", NO_U16), "vp1_mV": "vp1",
            "vp2_mV": "vp2"},
    0x6B6: {"segment": "segment", "tuning_sequence": "sequence", "measured_segment_mV": ("measured", NO_U16),
            "predicted_segment_mV": ("predicted", NO_U16), "innovation_mV": "innovation"},
    0x6B7: {"segment": "segment", "page": "page", "tuning_sequence": "sequence", "p_soc_1e9": ("p_soc", NO_U16),
            "p_vp1_1e9": ("p_vp1", NO_U16), "p_vp2_1e9": ("p_vp2", NO_U16), "p_r0_1e12": ("p_r0", NO_U16),
            "measurement_r_1e9": ("measurement_noise", NO_U16), "dt_clamp_count_low16": "dt_clamps",
            "innovation_reject_count_low16": "innovation_rejects", "fault_flags_low16": "fault_flags",
            "innovation_sigma_mV": "innovation_sigma", "p_soc_vp1_1e7": "p_soc_vp1", "p_soc_vp2_1e7": "p_soc_vp2",
            "p_vp1_vp2_1e7": "p_vp1_vp2"},
    0x6B8: {"segment": "segment", "page": "page", "tuning_sequence": "sequence", "r0_uohm": ("r0", NO_U16),
            "resistance_growth_1e4": ("growth", NO_U16), "confidence_pct": "confidence", "ekf_valid": "valid",
            "soh_status_low4": "status", "r0_update_rejected": "update_rejected",
            "reference_r0_uohm": ("reference_r0", NO_U16), "r0_variance_1e12": ("r0_variance", NO_U16),
            "r0_reject_flags_low16": "reject_flags"},
    0x6B9: {"segment": "segment", "page": "page", "tuning_sequence": "sequence",
            "raw_segment_mV": ("voltage_raw", NO_U16), "avg8_segment_mV": ("voltage_avg8", NO_U16),
            "iir_segment_mV": ("voltage_iir", NO_U16), "pack_current_0p1A": "pack_current",
            "surface_temp_0p1C": "surface_temp", "core_temp_0p1C": "core_temp",
            "measurement_sequence_low16": "measurement_sequence", "current_sequence_low16": "current_sequence",
            "measurement_age_10ms": "measurement_age", "current_age_10ms": "current_age",
            "fresh_temp_count": "fresh_temps", "model_domain_flags": "model_domain",
            "covariance_repair_count_low16": "covariance_repairs", "soh_accepted_sat8": "soh_accepted",
            "soh_rejected_sat8": "soh_rejected"},
    0x6BA: {"horizon_index": "horizon", "tuning_sequence": "sequence", "raw_model_discharge_0p1A": "model",
            "strategy_discharge_0p1A": "after_strategy", "final_discharge_0p1A": "final"},
    0x6BB: {"horizon_index": "horizon", "tuning_sequence": "sequence", "raw_model_charge_0p1A": "model",
            "strategy_charge_0p1A": "after_strategy", "final_charge_0p1A": "final"},
    0x6BC: {"page": "page", "horizon_index": "horizon", "tuning_sequence": "sequence",
            "discharge_binding": "discharge_binding", "discharge_segment": "discharge_segment",
            "discharge_cell": "discharge_cell", "charge_binding": "charge_binding",
            "charge_segment": "charge_segment", "charge_cell": "charge_cell",
            "discharge_min_cell_mV": ("discharge_min_cell", NO_U16), "charge_max_cell_mV": ("charge_max_cell", NO_U16),
            "discharge_power_0p1kW": "discharge_power"},
    0x6BD: {"page": "page", "tuning_sequence": "sequence", "fuse_valid": "valid",
            "fuse_authority_valid": "authority_valid", "budget_exhausted": "budget_used",
            "utilization_1e4": ("utilization", NO_U16), "estimated_temp_0p1C": "temperature",
            "temperature_derating_1e4": ("derating", NO_U16), "reason_flags_low8": "reasons_low",
            "effective_current_0p1A": "effective_current", "equivalent_25C_current_0p1A": "equivalent_current",
            "fuse_reason_flags_full16": "reasons", "typical_melt_time_0p1s": ("typical_melt_time", NO_U16),
            "usable_melt_time_0p1s": ("melt_time", NO_U16)},
    0x6BE: {"horizon_index": "horizon", "fuse_valid": "valid", "fuse_authority_valid": "authority_valid",
            "budget_exhausted": "budget_used", "fuse_cap_0p1A": ("fuse_limit", NO_U16),
            "hardware_cap_0p1A": ("hardware_limit", NO_U16), "sop_reason_flags_low16": "limit_reasons"},
    0x6BF: {"page": "page", "tuning_sequence": "sequence", "instance_count": "segments", "power_valid": "limit_valid",
            "power_authority_valid": "limit_authority", "estimator_step": "estimator_step",
            "source_tick_ms": "source_time", "measurement_sequence_low16": "measurement_sequence",
            "start_state": "start_state", "start_reason": "start_reason", "start_samples": "start_samples",
            "start_rejects": "start_rejects", "start_charge_0p01pct": ("start_charge", NO_U16)},
    0x6C0: {"horizon_index": "horizon", "tuning_sequence": "sequence", "charge_power_0p1kW": "charge_power",
            "sop_reason_flags_full32": "reasons"},
    0x6C9: {"sequence": "sequence", "stuff": "stuff", "form": "form", "ack": "acknowledge", "bit": "bit", "crc": "crc",
            "transmit_errors": "transmit_count", "receive_errors": "receive_count"},
    0x6F0: {"protocol_version": "version", "last_protected_sequence": "last_sequence",
            "last_detail_snapshot_sequence": "last_snapshot", "ams_fresh": "ams_fresh",
            "authority_valid": "authority_valid", "detail_snapshot_complete": "snapshot_complete",
            "ecu_raw_logger_overflow": "raw_log_overflow", "ecu_logger_crashed": "logger_crashed",
            "ecu_side_task_stopped": "side_task_stopped", "flags": 3, "rx_drop_diag": "receive_drops",
            "uptime_counter": "uptime"},
}
# In the ECU's own log only, with the bytes of the AMS message.
SAME_AS = {0x6F1: 0x6C5, 0x6F2: 0x6C8, 0x6F3: 0x6C9, 0x6F4: 0x6CA}


def decode_fields(can_id: int, data: bytes) -> dict[str, Any]:
    """The columns of one message, with names for the numbers that have some. can_list.py, which is written from
    can/messages.toml, knows where each field is. Empty for a message that only values() knows."""
    listed_id = SAME_AS.get(can_id, can_id)
    m = read(listed_id, data)
    out: dict[str, Any] = {}
    for column, field in COLUMNS.get(listed_id, {}).items():
        name, missing = field if isinstance(field, tuple) else (field, None)
        if isinstance(name, int):
            out[column] = data[name]
        elif name in m:
            out[column] = known(m[name], missing)
    if can_id == 0x68C:
        return {"pack_current_a": m["current"] / 10.0, "valid": m["valid"], "sequence": m["sequence"]} | ({
            # Only with AMS_CURRENT_STREAM: the last 20 ms.
            "average_20ms_a": m["average"] / 10.0, "rms_20ms_a": m["rms"] / 10.0} if m["average_valid"] else {})
    if can_id == 0x69D:
        return out | {"reset_flags": f"0x{m['reset_flags']:08X}",
                      "last_panic": name_of(AMS_PANIC_REASONS, m["last_panic"])}
    if can_id == 0x69E:
        return out | {"last_block_reason": name_of(AMS_WATCHDOG_REASONS, m["last_block"])}
    if can_id == 0x6A0:
        return out | {f"cell{i}_mV": out[f"cell{i}_mV"] or None for i in range(3)}      # 0: not valid too
    if can_id == 0x6B8 and m["page"] == 0:
        return out | {"flags": data[7]}
    if can_id == 0x6BF and m["page"] >= 0x80:       # first charge estimate of a segment
        return out | {"segment": m["page"] - 0x80}
    if can_id == 0x6C1:
        # None: the AMS marked the value not valid.
        chips, weak, parallel = m["resets_valid"], m["weakest_valid"], m["parallel_checked"]
        warning = parallel and m["parallel_warning"]
        return {
            "sequence": m["sequence"],
            "chip_resets": m["chip_resets"] if chips else None,
            "chain_restarts": m["chain_restarts"] if chips else None,
            "weak_0p1pct": m["weakest_charge"] if weak else None,
            "weak_seg": m["weakest_segment"] if weak else None,
            "weak_cell": m["weakest_cell"] if weak else None,
            "weak_held": m["weakest_held"] if weak else None,
            "parallel_warn": m["parallel_warning"] if parallel else None,
            "parallel_seg": m["suspect_segment"] if warning else None,
            "parallel_cell": m["suspect_cell"] if warning else None,
        }
    if can_id == 0x6C2:
        event = m["chips"] != 0
        return {
            "sequence": m["sequence"], "chip_mask": m["chips"],
            "full_restart": m["full_restart"] if event else None,
            "bms_ok_dropped": m["bms_ok_dropped"] if event else None,
            # None: no event yet, or a full restart that still runs.
            "duration_ms": m["duration"] if m["finished"] else None,
            "quiet_recoveries": m["quiet_recoveries"], "full_restarts": m["full_restarts"],
        }
    if can_id == 0x6C3:
        return {
            "sequence": m["sequence"], "bms_ok": m["bms_ok"], "limit_held": m["limit_held"],
            "backup_limit": m["backup_limit"], "test_relaxed": m["test_relaxed"],
            "blockers": [name for bit, name in enumerate(AMS_BLOCKERS) if m["blockers"] >> bit & 1],
            "limit_reason": m["limit_reason"],
            "place": name_of(("none", "cell", "thermistor", "chip"), m["place"]),
            "segment": m["segment"], "index": m["index"], "detail_reason": m["detail"],
        }
    if can_id == 0x6C4:
        return {
            "sequence": m["sequence"], "bus_off": m["bus_offs"],
            "bad_replies": [m[f"bad_replies_{i}"] for i in range(1, 5)], "spi_errors": m["spi_errors"],
            "bad_current": m["bad_current"],
            # Place in the AMS's ams_reg_table.c, 0: none. EVT###.CSV has the name.
            "changed_register": m["changed_register"],
            "brownout_level": name_of(("not known", "off", "level 1", "level 2", "level 3"), m["brownout_level"]),
        }
    if can_id == 0x6C6:
        page, valid = m["page"], m["valid"]
        fields = {"sequence": m["sequence"], "chip": "processor" if page == 4 else f"segment {page + 1}",
                  "supply_mV": m["supply"] if valid else None, "temp_0p1C": m["temp"] if valid else None}
        if page == 4:
            return fields | {"dips": m["dips"], "reset_reason": name_of(CHIP_RESETS, m["reset_reason"])}
        return fields | {"digital_mV": m.get("digital_supply") if valid else None}
    if can_id == 0x6C7:
        fields = {"sequence": m["sequence"]}
        if m["part"] == 3:
            bands = (("to_1kHz", "to_1khz"), ("1_to_10kHz", "to_10khz"), ("10_to_50kHz", "to_50khz"))
            return (fields | {f"rms_mv_{c}_{b}": noise_level_mv(m[f"{f}_{c}"]) for c in ("50a", "800a") for b, f in bands}
                    | {"stream_starts": m["stream_starts"]})
        return fields | {
            "peak": m["part"] + 1, "hz": m["frequency"], "mv_50a": m["level_50a"] / 10.0,
            "mv_800a": m["level_800a"] / 10.0, "verdict": name_of(NOISE_VERDICTS, m["verdict"]),
            "out_of_range_50a": m["out_of_range_50a"], "out_of_range_800a": m["out_of_range_800a"],
        }
    if listed_id == 0x6C8:
        return {
            "task": name_of(AMS_RUN_TASKS if can_id == 0x6C8 else ECU_RUN_TASKS, m["task"]),
            "math_errors": [n for n, f in zip(FPU_ERRORS, ("not_a_number", "divided_by_0", "too_large")) if m[f]],
            "cpu_pct": m["processor_time"] / 10.0, "longest_ms": m["longest"] / 100.0,
            "stack_free_words": m["stack_free"],
        }
    if listed_id == 0x6CA:
        ams, about, number = can_id == 0x6CA, m["about"], m["number"]
        tasks = AMS_RUN_TASKS if ams else ECU_RUN_TASKS
        if about == 0:
            return {"about": "task", "name": name_of(tasks, number), "late": m["late"], "skipped": m["skipped"],
                    "longest_cycle_ms": m["longest_cycle"] / 100.0}
        if about == 1:
            return {"about": "interrupts", "cpu_pct": m["processor_time"] / 10.0, "longest_ms": m["longest"] / 100.0,
                    "per_second": m["per_second"]}
        if about == 2:
            who = lambda n: "-" if n == 0xFF else name_of(tasks, n)
            return {"about": "lock", "name": name_of(AMS_LOCKS if ams else ECU_LOCKS, number),
                    "longest_wait_ms": m["longest_wait"] / 100.0, "waited": who(m["waited"]), "held": who(m["held"]),
                    "waits": m["waits"], "timeouts": m["time_outs"]}
        if about == 3:
            return {"about": "queue", "name": name_of(AMS_QUEUES if ams else ECU_QUEUES, number),
                    "most_used": m["most_used"], "size": m["size"], "lost": m["lost"]}
        if about == 4:
            return {"about": "interrupts_off", "longest_us": m["longest_off"], "code": f"0x{m['code']:08X}"}
        return {}
    if can_id in (0x706, 0x707):
        # -32768: not known.
        scale, unit = (1000, "g") if can_id == 0x706 else (10, "degs")
        fields = {f"{n}_{unit}": None if m[n] == NO_I16 else m[n] / scale for n in ("x", "y", "z")}
        if can_id == 0x707:
            return fields | {"bus_freed": m["bus_freed"]}
        return fields | {"temperature_C": None if m["temperature"] == NO_I16 else m["temperature"] / 10}
    if can_id == 0x0A8:
        return {
            "flux_command_wb": le_i16(data, 0) / 1000, "flux_wb": le_i16(data, 2) / 1000,
            "id_a": le_i16(data, 4) / 10, "iq_a": le_i16(data, 6) / 10,
        }
    if can_id == 0x0AD:
        return {
            "modulation_index": le_i16(data, 0) / 10000, "flux_weakening_a": le_i16(data, 2) / 10,
            "id_command_a": le_i16(data, 4) / 10, "iq_command_a": le_i16(data, 6) / 10,
        }
    if listed_id == 0x6C5 and m["part"] > 6:
        places = [m.get("call_newer", 0), m.get("call_older", 0)]
        return {"part": "calls", "copy": m["copy"], "number_low": m["number_low"], "calls": [
            f"0x{(p & 0x7FFFFF) | (0 if p & 0x800000 else 0x08000000):08X}" for p in places if p]}
    if listed_id == 0x6C5:
        # Every part has a small and a large number.
        return {
            "part": name_of(CRASH_PARTS, m["part"]), "copy": m["copy"], "number_low": m["number_low"],
            "small": int.from_bytes(data[2:4], "big"), "word": f"0x{int.from_bytes(data[4:8], 'big'):08X}",
        }
    return out


# chip_reset_t of platform/health/chip_supply.h.
CHIP_RESETS = ("unknown", "power-up", "brown-out", "watchdog", "software", "reset pin")

# RCC_CSR reset flags, as stored in the reset_cause column.
RESET_FLAGS = {
    25: "brown-out", 26: "reset pin", 27: "power-on", 28: "software",
    29: "watchdog", 30: "window watchdog", 31: "low power",
}


# ecu_torque_clamp_reason_t, in order.
REJECTION_REASONS = (
    "none", "zero request", "input invalid", "calibration invalid", "AMS limit invalid",
    "direction inhibit", "current limit", "reversal wait", "search exhausted",
    "limit tightened late", "transition limit", "operating point changed",
    "CM200 capability below the command", "current trip", "execution bound", "command too old")


# torque_by_t of ECU/logic/torque/torque_chain.h, in order: torque_set_by, and the bits of
# torque_lowered_by.
TORQUE_BY = ("pedal", "fault", "not_ready", "lift_pedal", "inverter_limit", "ceiling", "ramp",
             "battery_limit", "too_late", "changed_before_send")


def summarize_torque(rows: list[dict[str, str]]) -> None:
    """What lowered the torque, in how many rows."""
    if "torque_lowered_by" not in rows[0]:
        return
    masks = [int(row["torque_lowered_by"]) for row in rows]
    count = {name: sum(mask >> bit & 1 for mask in masks) for bit, name in enumerate(TORQUE_BY)}
    found = [f"{name} {n}" for name, n in sorted(count.items(), key=lambda c: -c[1]) if n]
    print(f"torque lowered by (rows of {len(rows)}): {', '.join(found) or 'nothing'}")


def write_noise(path: Path, records) -> int:
    """One row per noise spectrum, with the motor's and the inverter's frequency at that time."""
    motor_hz = switching = None
    peaks: list[dict[str, Any]] = []
    rows = 0
    with path.open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow(["timestamp_ms", "inverter_switching_kHz", "motor_electrical_Hz", "peak_1", "peak_2",
                         "peak_3", *[f"rms_mv_{c}_{b}" for c in ("50a", "800a")
                                     for b in ("to_1kHz", "1_to_10kHz", "10_to_50kHz")], "stream_starts"])
        for ts, _, can_id, dlc, _, data in records:
            if dlc != 8:
                continue
            if can_id == 0x0A5:
                motor_hz = abs(le_i16(data, 2)) * 10 / 60    # 10 pole pairs
            elif can_id == 0x0AA:
                switching = data[1]
            elif can_id == 0x6C7:
                fields = decode_fields(can_id, data)
                if "peak" in fields:
                    peaks = (peaks if fields["peak"] > 1 else []) + [fields]
                    continue
                words = [noise_words(p, motor_hz, switching) if p["hz"] else "" for p in peaks]
                writer.writerow([ts, "" if switching is None else switching,
                                 "" if motor_hz is None else round(motor_hz, 1), *(words + [""] * 3)[:3],
                                 *[v for k, v in fields.items() if k.startswith("rms_mv")],
                                 fields["stream_starts"]])
                rows += 1
    return rows


def summarize_session(path: Path) -> None:
    """Print firmware, reset cause, CAN errors and raw sensor ranges."""
    number = path.stem[3:]
    for name, wanted in ((f"META{number}.TXT", ("ecu_image=", "ams_image=")),
                         (f"EVT{number}.CSV", (",AMS_FW,",))):
        side = path.with_name(name)
        if side.exists():
            for line in side.read_text(errors="replace").splitlines():
                if any(key in line for key in wanted):
                    print(line)
    with path.open(newline="", errors="replace") as stream:
        # A row cut short by a power loss is left out.
        rows = [row for row in csv.DictReader(stream) if None not in row.values()]
    print(f"rows: {len(rows)}")
    if not rows or "reset_cause" not in rows[0]:
        return
    summarize_torque(rows)
    cause = int(rows[0]["reset_cause"])
    names = [text for bit, text in RESET_FLAGS.items() if cause >> bit & 1]
    print(f"reset cause: {', '.join(names) or 'none'} (0x{cause:08X})")
    for key in ("can_soft_errors", "can_resends"):
        print(f"{key}: {rows[0][key]} at the start, {rows[-1][key]} at the end")
    for key in ("apps1_raw", "apps2_raw", "bse1_raw", "bse2_raw"):
        values = [int(row[key]) for row in rows]
        print(f"{key}: {min(values)} to {max(values)}")
    print(f"rows with HV while BMS_OK is low: {sum(row['hv_bms_warn'] == '1' for row in rows)}")
    if "noise_frames" in rows[0]:
        end = rows[-1]
        print(f"AMS noise: bus-offs {end['noise_bus_off']}, bad replies "
              + " ".join(end[f"noise_bad_seg{n}"] for n in range(1, 5))
              + f", SPI errors {end['noise_spi']}, bad current samples {end['noise_bad_current']}")
        print(f"SD card: {end['sd_retries']} blocks tried again, "
              f"{end['sd_restarts']} new sessions after an error")
    for board in ("ecu", "ams"):
        volts = [int(row[f"{board}_3v3_mV"]) for row in rows if row.get(f"{board}_3v3_mV", "-1000") != "-1000"]
        if volts:
            print(f"{board.upper()} 3.3 V supply: {min(volts)} to {max(volts)} mV, "
                  f"dips below 2.9 V: {rows[-1][f'{board}_supply_dips']}")
    if "ams_chip_resets" not in rows[0]:
        return
    # -1: not known, or the AMS does not send it.
    for key in ("ams_chip_resets", "ams_chain_restarts", "ams_weak_0p1pct"):
        values = [int(row[key]) for row in rows if row[key] != "-1"]
        print(f"{key}: {f'{min(values)} to {max(values)}' if values else 'not known'}")
    known = [row["ams_parallel_warn"] for row in rows if row["ams_parallel_warn"] != "-1"]
    print(f"rows with a parallel connection warning: {known.count('1') if known else 'not known'}")
    if "commit_rejections" not in rows[0]:
        return
    print(f"commit_rejections: {rows[0]['commit_rejections']} at the start, "
          f"{rows[-1]['commit_rejections']} at the end")
    reason = int(rows[-1]["last_rejection_reason"])
    name = REJECTION_REASONS[reason] if reason < len(REJECTION_REASONS) else "unknown"
    print(f"last rejection: {name} ({reason})")
    if "ams_reset_seq" not in rows[0]:
        return
    for key in ("ams_quiet_recoveries", "ams_full_restarts"):
        values = [int(row[key]) for row in rows if row[key] != "-1"]
        print(f"{key}: {f'{values[0]} at the start, {values[-1]} at the end' if values else 'not known'}")
    seen = None
    for row in rows:
        now = [row[key] for key in ("ams_reset_seq", "ams_reset_chips", "ams_reset_full",
                                    "ams_reset_bms_dropped", "ams_reset_ms")]
        if now[1] not in ("-1", "0") and now != seen:
            seen = now
            chips = [str(bit) for bit in range(8) if int(now[1]) >> bit & 1]
            print(f"  chip {', '.join(chips)} reset: {'full restart' if now[2] == '1' else 'quiet'}, "
                  f"{now[4] if now[4] != '-1' else 'still running, ?'} ms, "
                  f"BMS_OK {'dropped' if now[3] == '1' else 'stayed'}")


def iter_records(raw: bytes) -> Iterable[tuple[int, int, int, int, int, bytes]]:
    payload_bytes = len(raw) - HEADER_SIZE
    complete_records = payload_bytes // RECORD.size
    for index in range(complete_records):
        off = HEADER_SIZE + index * RECORD.size
        ts, seq, can_id, dlc, flags, data, _ = RECORD.unpack_from(raw, off)
        yield ts, seq, can_id, dlc, flags, data


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("-o", "--output", type=Path)
    parser.add_argument(
        "--no-derived", action="store_true",
        help="only write the one-row-per-CAN-frame CSV"
    )
    parser.add_argument(
        "--plot", action="store_true",
        help="also write *_plot.csv for PlotJuggler: time in s and one column per signal"
    )
    args = parser.parse_args()

    if args.input.suffix.lower() == ".csv":
        summarize_session(args.input)
        return 0

    output = args.output or args.input.with_suffix(".csv")
    raw = args.input.read_bytes()
    if len(raw) < HEADER_SIZE or raw[:7] != b"DERCAN1":
        raise SystemExit("not a DER26 raw CAN log")

    schema = raw[8]
    record_size = int.from_bytes(raw[10:12], "little")
    if record_size != RECORD.size:
        raise SystemExit(f"unsupported record size {record_size}")

    payload_bytes = len(raw) - HEADER_SIZE
    complete_records, trailing = divmod(payload_bytes, RECORD.size)
    records = list(iter_records(raw))

    with output.open("w", newline="") as stream:
        writer = csv.writer(stream)
        writer.writerow([
            "timestamp_ms", "sequence", "id_hex", "id_name", "dlc",
            "standard", "remote", "known_ams", "known_cm200", "parsed",
            "payload_hex", "decoded_fields_json", *[f"data{i}" for i in range(8)]
        ])
        for ts, seq, can_id, dlc, flags, data in records:
            valid_dlc = min(dlc, 8)
            fields = decode_fields(can_id, data) or {name.rpartition("/")[2]: v for name, v in values(can_id, data).items()}
            writer.writerow([
                ts, seq, f"0x{can_id:X}", ID_NAMES.get(can_id, ""), dlc,
                int(bool(flags & 1)), int(bool(flags & 2)),
                int(bool(flags & 4)), int(bool(flags & 8)),
                int(bool(flags & 16)), data[:valid_dlc].hex().upper(),
                json.dumps(fields, sort_keys=True, separators=(",", ":")) if fields else "",
                *data,
            ])

    derived_paths: list[Path] = []
    if not args.no_derived:
        stem = output.with_suffix("")
        cell_path = stem.parent / f"{stem.name}_ams_cells.csv"
        temp_path = stem.parent / f"{stem.name}_ams_temps.csv"
        snapshot_path = stem.parent / f"{stem.name}_ams_snapshots.csv"
        apm_path = stem.parent / f"{stem.name}_ams_apm.csv"
        ekf_path = stem.parent / f"{stem.name}_ams_ekf.csv"
        cov_path = stem.parent / f"{stem.name}_ams_ekf_cov.csv"
        soh_path = stem.parent / f"{stem.name}_ams_soh.csv"
        sop_path = stem.parent / f"{stem.name}_ams_sop.csv"
        fuse_path = stem.parent / f"{stem.name}_ams_fuse.csv"
        context = SnapshotContext()

        with (
            cell_path.open("w", newline="") as cell_stream,
            temp_path.open("w", newline="") as temp_stream,
            snapshot_path.open("w", newline="") as snapshot_stream,
            apm_path.open("w", newline="") as apm_stream,
            ekf_path.open("w", newline="") as ekf_stream,
            cov_path.open("w", newline="") as cov_stream,
            soh_path.open("w", newline="") as soh_stream,
            sop_path.open("w", newline="") as sop_stream,
            fuse_path.open("w", newline="") as fuse_stream,
        ):
            cell_writer = csv.writer(cell_stream)
            temp_writer = csv.writer(temp_stream)
            snap_writer = csv.writer(snapshot_stream)
            apm_writer = csv.writer(apm_stream)
            common_tuning = [
                "timestamp_ms", "can_sequence", "frame", "segment", "page",
                "horizon_index", "tuning_sequence",
            ]
            ekf_fields = common_tuning + [
                "soc_0p01pct", "vp1_mV", "vp2_mV",
                "measured_segment_mV", "predicted_segment_mV", "innovation_mV",
                "raw_segment_mV", "avg8_segment_mV", "iir_segment_mV",
                "pack_current_0p1A", "surface_temp_0p1C", "core_temp_0p1C",
                "measurement_sequence_low16", "current_sequence_low16",
                "measurement_age_10ms", "current_age_10ms", "fresh_temp_count",
                "model_domain_flags", "covariance_repair_count_low16", "soh_accepted_sat8",
                "soh_rejected_sat8", "instance_count", "power_valid",
                "power_authority_valid", "estimator_step", "source_tick_ms",
            ]
            cov_fields = common_tuning + [
                "p_soc_1e9", "p_vp1_1e9", "p_vp2_1e9", "p_r0_1e12",
                "measurement_r_1e9", "dt_clamp_count_low16",
                "innovation_reject_count_low16", "fault_flags_low16",
                "innovation_sigma_mV", "p_soc_vp1_1e7", "p_soc_vp2_1e7",
                "p_vp1_vp2_1e7",
            ]
            soh_fields = common_tuning + [
                "r0_uohm", "resistance_growth_1e4", "confidence_pct",
                "ekf_valid", "soh_status_low4", "r0_update_rejected", "flags",
                "reference_r0_uohm", "r0_variance_1e12",
                "r0_reject_flags_low16",
            ]
            sop_fields = common_tuning + [
                "raw_model_discharge_0p1A", "strategy_discharge_0p1A",
                "final_discharge_0p1A", "raw_model_charge_0p1A",
                "strategy_charge_0p1A", "final_charge_0p1A",
                "discharge_binding", "discharge_segment", "discharge_cell",
                "charge_binding", "charge_segment", "charge_cell",
                "discharge_min_cell_mV", "charge_max_cell_mV",
                "discharge_power_0p1kW", "charge_power_0p1kW",
                "sop_reason_flags_full32",
            ]
            fuse_fields = common_tuning + [
                "fuse_valid", "fuse_authority_valid", "budget_exhausted",
                "utilization_1e4", "estimated_temp_0p1C",
                "temperature_derating_1e4", "reason_flags_low8",
                "effective_current_0p1A", "equivalent_25C_current_0p1A",
                "usable_melt_time_0p1s", "fuse_cap_0p1A",
                "hardware_cap_0p1A", "sop_reason_flags_low16",
                "fuse_reason_flags_full16", "typical_melt_time_0p1s",
            ]
            ekf_writer = csv.DictWriter(ekf_stream, fieldnames=ekf_fields,
                                        extrasaction="ignore")
            cov_writer = csv.DictWriter(cov_stream, fieldnames=cov_fields,
                                        extrasaction="ignore")
            soh_writer = csv.DictWriter(soh_stream, fieldnames=soh_fields,
                                        extrasaction="ignore")
            sop_writer = csv.DictWriter(sop_stream, fieldnames=sop_fields,
                                        extrasaction="ignore")
            fuse_writer = csv.DictWriter(fuse_stream, fieldnames=fuse_fields,
                                         extrasaction="ignore")
            for writer in (ekf_writer, cov_writer, soh_writer, sop_writer, fuse_writer):
                writer.writeheader()
            context_header = [
                "logger_protocol", "logger_sequence", "phase", "phase_count",
                "measurement_sequence",
            ]
            cell_writer.writerow([
                "timestamp_ms", "can_sequence", *context_header,
                "segment", "cell_index_zero_based", "cell_number", "millivolts", "valid",
            ])
            temp_writer.writerow([
                "timestamp_ms", "can_sequence", *context_header,
                "segment", "sensor_index_zero_based", "temp_0p1C", "valid",
            ])
            snap_writer.writerow([
                "timestamp_ms", "can_sequence", *context_header,
            ])
            apm_writer.writerow([
                "timestamp_ms", "can_sequence", *context_header,
                "frame", "i1_0p01A", "i2_0p01A", "v1_0p1V", "v2_0p1V",
                "flags", "stage", "reason", "device_id", "conversion_count",
                "age_ms", "i1_raw", "vb1_raw", "conversion_phase",
                "calibration_profile",
            ])

            def ctx() -> list[int | None]:
                return [
                    context.version, context.logger_sequence, context.phase,
                    context.phase_count, context.measurement_sequence,
                ]

            for ts, seq, can_id, _dlc, _flags, data in records:
                fields = decode_fields(can_id, data)
                if can_id == 0x6AD:
                    context = SnapshotContext(
                        version=fields["protocol_version"], logger_sequence=fields["logger_sequence"],
                        phase=fields["phase"], phase_count=fields["phase_count"],
                        measurement_sequence=fields["measurement_sequence"],
                    )
                    snap_writer.writerow([ts, seq, *ctx()])
                elif can_id == 0x6A0:
                    for offset in range(3):
                        value, index = fields[f"cell{offset}_mV"], fields["start_cell"] + offset
                        cell_writer.writerow([
                            ts, seq, *ctx(), fields["segment"], index, index + 1,
                            "" if value is None else value, int(value is not None),
                        ])
                elif can_id == 0x6A1:
                    for offset in range(3):
                        value = fields[f"temp{offset}_0p1C"]
                        temp_writer.writerow([
                            ts, seq, *ctx(), fields["segment"], fields["start_sensor"] + offset,
                            "" if value is None else value, int(value is not None),
                        ])
                elif can_id in (0x6AE, 0x6AF, 0x6B0):
                    apm_writer.writerow([
                        ts, seq, *ctx(), ID_NAMES[can_id],
                        fields.get("i1_0p01A", ""), fields.get("i2_0p01A", ""),
                        fields.get("v1_0p1V", ""), fields.get("v2_0p1V", ""),
                        fields.get("flags", ""), fields.get("stage", ""),
                        fields.get("reason", ""), fields.get("device_id", ""),
                        fields.get("conversion_count", ""), fields.get("age_ms", ""),
                        fields.get("i1_raw", ""), fields.get("vb1_raw", ""),
                        fields.get("conversion_phase", ""),
                        fields.get("calibration_profile", ""),
                    ])
                elif 0x6B5 <= can_id <= 0x6C0:
                    row = {
                        "timestamp_ms": ts, "can_sequence": seq,
                        "frame": ID_NAMES[can_id], **fields,
                    }
                    if can_id in (0x6B5, 0x6B6, 0x6B9, 0x6BF):
                        ekf_writer.writerow(row)
                    elif can_id == 0x6B7:
                        cov_writer.writerow(row)
                    elif can_id == 0x6B8:
                        soh_writer.writerow(row)
                    elif can_id in (0x6BA, 0x6BB, 0x6BC, 0x6C0):
                        sop_writer.writerow(row)
                    else:
                        fuse_writer.writerow(row)

        derived_paths.extend([
            cell_path, temp_path, ekf_path, cov_path, soh_path, sop_path,
            fuse_path, snapshot_path, apm_path,
        ])

    if not args.no_derived and any(record[2] == 0x6C7 for record in records):
        noise_path = output.with_suffix("").parent / f"{output.with_suffix('').name}_ams_noise.csv"
        write_noise(noise_path, records)
        derived_paths.append(noise_path)

    if not args.no_derived and any(record[2] == 0x6CB for record in records):
        import fault_snapshot
        derived_paths.extend(fault_snapshot.write(output, records))

    if args.plot:
        from plot_signals import write_plot
        plot_path = output.with_suffix("").parent / f"{output.with_suffix('').name}_plot.csv"
        rows, signals = write_plot(plot_path, records, decode_fields)
        derived_paths.append(plot_path)
        print(f"plot rows={rows} signals={signals}")

    print(f"decoded schema={schema} records={complete_records} trailing_bytes={trailing}")
    print(output)
    for path in derived_paths:
        print(path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
