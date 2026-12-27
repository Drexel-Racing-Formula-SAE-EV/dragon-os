#!/usr/bin/env python3
# Author: Mahad Faisal* (2026)
"""Fail if a file includes something from a layer it should not use.

    check_layers.py AMS|ECU|platform

Each layer may include itself and the layers listed for it in ALLOWED.
A board and platform/log/ may use can/generated/, a board also platform/. Those two may use nothing of a board.
logic/, platform/lib/ and platform/log/ must also stay free of ST, FreeRTOS and
CubeMX headers, so they run on a PC.
Known exceptions are in ci/<board>/layer_exceptions.txt. The list may only
shrink: a line that is no longer needed also fails the check.
"""
import re
import sys
from pathlib import Path

PURE = {"platform/lib", "platform/log", "can/generated"}  # no ST, FreeRTOS or CubeMX headers
SHARED = PURE | {"platform"}
ALLOWED = {
    "app": {"logic", "drivers", "board", "config", "chip"} | SHARED,
    "logic": {"config"} | PURE,
    "drivers": {"board", "config", "chip"} | SHARED,
    "board": {"config", "chip"} | SHARED,
    "config": set(),
    "platform": {"chip"} | PURE,
    "platform/lib": set(),
    "platform/log": {"platform/lib", "can/generated"},
    "can/generated": set(),
}
CHIP = re.compile(
    r"^(stm32f7\w*|main|cmsis\w*|core_cm7|FreeRTOS\w*|task|queue|semphr|timers|event_groups"
    r"|ff|fatfs|diskio|user_diskio\w*)\.h$"
)
VENDOR = ("board/Drivers/", "board/Middlewares/")
INCLUDE = re.compile(r'^\s*#\s*include\s*["<]([^">]+)[">]', re.M)

root = Path(sys.argv[1]).resolve()
repo = Path(__file__).resolve().parents[2]
shared = root == repo / "platform"
listing = repo / "ci" / root.name.lower() / "layer_exceptions.txt"
exceptions = set() if shared else {
    line.split("#")[0].strip()
    for line in listing.read_text().splitlines()
    if line.split("#")[0].strip()
}


def layer_of(path):
    two = "/".join(path.split("/")[:2])
    return two if two in PURE else path.split("/")[0]


found = set()
missing = []
files = 0
folders = [root, repo / "can/generated"] if shared else [
    root / name for name in ("app", "board", "config", "drivers", "logic")]
for folder in folders:
    for path in sorted(folder.rglob("*")):
        rel = path.relative_to(repo if shared else root).as_posix()
        layer = layer_of(rel)
        if path.suffix not in {".c", ".h", ".inc"} or rel.startswith(VENDOR) or "host_tests/" in rel:
            continue
        files += 1
        for name in INCLUDE.findall(path.read_text(errors="replace")):
            if "/" in name and layer_of(name) in ALLOWED:
                target = layer_of(name)
                if not (root / name).is_file() and not (repo / name).is_file():
                    missing.append(f"{rel}: {name} does not exist")
            elif CHIP.match(name):
                target = "chip"
            else:
                continue
            if target != layer and target not in ALLOWED[layer]:
                found.add(f"{rel} -> {name}")

new = sorted(found - exceptions)
stale = sorted(exceptions - found)
for line in missing:
    print("MISSING ", line)
for line in new:
    print("NEW     ", line)
for line in stale:
    print("REMOVE  ", line, "(no longer needed, delete it from layer_exceptions.txt)")
if missing or new or stale:
    sys.exit(f"Layer check failed: {len(new)} new, {len(stale)} stale, {len(missing)} missing.")
print(f"Layer check passed: {files} files, {len(exceptions)} known exceptions.")
