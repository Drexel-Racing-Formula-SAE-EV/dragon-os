#!/usr/bin/env python3
# Author: Mahad Faisal* (2026)
"""Verify the validated DER26 F767 CAN timing/clock contract."""
from pathlib import Path
import re
import sys

root = Path(sys.argv[1] if len(sys.argv) > 1 else "ECU").resolve()

def r(rel):
    p=root/rel
    if not p.exists():
        raise SystemExit(f"FAIL missing {rel}")
    return p.read_text(errors="replace")

app = r("app/app.h")
board = r("app/board.c")
canbus = r("drivers/canbus.c")
main = r("board/Core/Src/main.c")
ioc = r("board/DER26-ECU.ioc")
driver = r("../platform/can/can_f7.c")
btr = re.search(
    r"CAN1->BTR = \((\d+)u << CAN_BTR_SJW_Pos\) \| "
    r"\((\d+)u << CAN_BTR_TS2_Pos\) \| \((\d+)u << CAN_BTR_TS1_Pos\) \|\s*"
    r"\(\(CLOCK_KHZ / \(BIT_QUANTA \* c->kbps\)\) - 1u\);",
    driver,
)
clock = re.search(r"^#define CLOCK_KHZ (\d+)u\b", driver, re.M)
quanta = re.search(r"^#define BIT_QUANTA (\d+)u\b", driver, re.M)

checks = {
    "default vehicle bitrate 1000 kbps": "#define DER26_CAN_BITRATE_KBPS 1000u" in app,
    "configured bitrate reaches the shared driver": (
        "canbus_device_init(&dev->canbus, DER26_CAN_BITRATE_KBPS)" in board
        and ".kbps = dev->kbps" in canbus
    ),
    "SJW 2 TQ, BS1 15 TQ, BS2 2 TQ": btr and btr.groups() == ("1", "1", "14"),
    "1M/500k/250k prescalers 3/6/12": (
        clock and quanta and clock.group(1) == "54000" and quanta.group(1) == "18"
        and all(
            int(clock.group(1)) == prescaler * int(quanta.group(1)) * rate
            for rate, prescaler in ((1000, 3), (500, 6), (250, 12))
        )
    ),
    "HSE PLL and APB1 clock": all(setting in main for setting in (
        "RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE",
        "RCC_OscInitStruct.PLL.PLLM = 4;",
        "RCC_OscInitStruct.PLL.PLLN = 216;",
        "RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;",
        "RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;",
        "RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;",
        "RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;",
    )),
    "IOC HSE source": "RCC.PLLSourceVirtual=RCC_PLLSOURCE_HSE" in ioc,
    "IOC APB1 54 MHz from 8 MHz HSE": (
        "RCC.APB1Freq_Value=54000000" in ioc and "RCC.HSE_VALUE=8000000" in ioc
    ),
    "IOC 1M prescaler": "CAN1.Prescaler=3" in ioc,
    "IOC SJW2": "CAN1.SJW=CAN_SJW_2TQ" in ioc,
    "IOC 1M computed rate": "CAN1.CalculateBaudRate=1000000" in ioc,
}
failed=[name for name,ok in checks.items() if not ok]
if failed:
    raise SystemExit("FAIL CAN clock contract: " + ", ".join(failed))

print("PASS ECU 54-MHz/HSE-derived 1M/500k/250k CAN timing contract (SJW=2)")
