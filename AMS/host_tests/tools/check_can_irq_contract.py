#!/usr/bin/env python3
# Author: Mahad Faisal* (2026)
"""Verify CAN1 NVIC/handler coverage matches the enabled CAN events."""
from pathlib import Path
import re
import sys

ROOT = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parents[2]
canbus = "".join(path.read_text() for path in sorted((ROOT / "drivers/can").glob("canbus*.c")))
msp = (ROOT / "board/Core/Src/stm32f7xx_hal_msp.c").read_text()
it_c = (ROOT / "board/Core/Src/stm32f7xx_it.c").read_text()
it_h = (ROOT / "board/Core/Inc/stm32f7xx_it.h").read_text()
ioc_files = sorted((ROOT / "board").glob("*.ioc"))
if not ioc_files:
    raise SystemExit("FAIL no CubeMX .ioc found")
ioc_configs = {path.name: path.read_text() for path in ioc_files}
rtos = (ROOT / "board/Core/Inc/FreeRTOSConfig.h").read_text()

def priority_limit(name):
    match = re.search(rf"^#define\s+{name}\s+(\d+)\s*$", rtos, re.M)
    if not match:
        raise SystemExit(f"FAIL cannot resolve {name}")
    return int(match.group(1))

ceiling = priority_limit("configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY")
lowest = priority_limit("configLIBRARY_LOWEST_INTERRUPT_PRIORITY")
if not 0 < ceiling <= lowest < 16:
    raise SystemExit("FAIL invalid Cortex-M7 FreeRTOS IRQ limits")

for setting in (".send_events = true", ".receive_events = 1u", ".bus_off_events = true"):
    if setting not in canbus:
        raise SystemExit(f"FAIL CAN interrupt setting missing: {setting}")
# ERRI means a bus-off to the AMS, so no other error may raise it. FIFO1 is polled.
if ".error_events" in canbus:
    raise SystemExit("FAIL shared ERRI decoding must handle other errors before enabling them")

# bxCAN routes the enabled classes above to RX0, TX, and SCE respectively.
required_vectors = ["CAN1_RX0", "CAN1_TX", "CAN1_SCE"]
for vector in required_vectors:
    irq = f"{vector}_IRQn"
    handler = f"{vector}_IRQHandler"
    priorities = re.findall(rf"HAL_NVIC_SetPriority\({irq},\s*(\d+),\s*(\d+)\);", msp)
    if len(priorities) != 1:
        raise SystemExit(f"FAIL expected exactly one priority assignment for {irq}")
    priority, subpriority = map(int, priorities[0])
    if not ceiling <= priority <= lowest or subpriority != 0:
        raise SystemExit(f"FAIL {irq} priority violates FreeRTOS ISR API contract")
    for name, ioc in ioc_configs.items():
        setting = re.search(rf"^NVIC\.{irq}=(.*)$", ioc, re.M)
        fields = setting.group(1).replace("\\:", ":").split(":") if setting else []
        if fields[:3] != ["true", str(priority), str(subpriority)]:
            raise SystemExit(f"FAIL {name}: {irq} enable/priority differs from generated HAL")
    if f"HAL_NVIC_EnableIRQ({irq});" not in msp:
        raise SystemExit(f"FAIL {irq} is not enabled in HAL_CAN_MspInit")
    if f"HAL_NVIC_DisableIRQ({irq});" not in msp:
        raise SystemExit(f"FAIL {irq} is not disabled in HAL_CAN_MspDeInit")
    if handler not in it_h:
        raise SystemExit(f"FAIL {handler} prototype missing")
    block = re.search(rf"void\s+{handler}\s*\(void\)\s*\{{(.*?)\n\}}", it_c, re.S)
    if not block or "canbus_irq_handler();" not in block.group(1):
        raise SystemExit(f"FAIL {handler} bypasses deferred CAN mailbox refill")

if "can_events()" not in canbus:
    raise SystemExit("FAIL the CAN interrupt does not collect the controller's events")

print("PASS CAN1 RX0/TX/SCE interrupt coverage matches canbus.c and " + ", ".join(ioc_configs))
