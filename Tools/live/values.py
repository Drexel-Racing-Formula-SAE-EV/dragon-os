# Author: Mahad Faisal* (2026)
"""Names and numbers of one CAN message. The log decoder knows most of them, can/messages.toml the rest."""
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Tools/logs"))
from can_list import values as listed  # noqa: E402
from decode_can_log import decode_fields  # noqa: E402
from plot_signals import signals  # noqa: E402

MESSAGES = tomllib.loads((ROOT / "can/messages.toml").read_text(encoding="utf-8"))


def values_of(can_id, data):
    """Name to number for a message with 11-bit id. Empty when nobody knows it."""
    if len(data) != 8:
        return {}
    if can_id == 0x0C0:
        return {"ecu/torque_request_Nm": int.from_bytes(data[:2], "little", signed=True) / 10,
                "ecu/inverter_enable": data[5] & 1}
    return signals(can_id, data, decode_fields) or listed(can_id, data)
