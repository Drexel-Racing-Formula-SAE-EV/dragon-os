#!/usr/bin/env python3
# Author: Mahad Faisal* (2026)
"""Run can_scenarios.c as ARM code, with the real can_f7.c, in an emulated chip.

    emulate.py <folder for the build>       needs arm-none-eabi-gcc, unicorn and pyelftools

The functions of bus.h are empty in the program. The emulator stops at them and changes the
CAN controller of bxcan.py instead."""
import subprocess
import sys
from pathlib import Path

from elftools.elf.elffile import ELFFile
from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_MODE_MCLASS, UC_MODE_THUMB, Uc
from unicorn.arm_const import (UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_SP,
                               UC_CPU_ARM_CORTEX_M7)

sys.path.insert(0, str(Path(__file__).parent))
from bxcan import ALST, BASE, CAN, TERR, TXOK  # noqa: E402

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
CHIP = REPO / "ECU/board/Drivers/CMSIS"
BUS = "reset blocked off errors frame frame_late talking end wants mailbox interrupt".split()
END = 0x081F0000


def build(out):
    out.mkdir(parents=True, exist_ok=True)
    stubs = out / "bus_stubs.c"
    stubs.write_text("".join(f"__attribute__((noinline, used)) int bus_{n}(void) {{ __asm volatile(\"\"); return {i}; }}\n" for i, n in enumerate(BUS))
                     + "extern int (*const can_scenarios[])(void); void *const keep = (void *)can_scenarios;\n")
    elf = out / "can_scenarios.elf"
    subprocess.run(["arm-none-eabi-gcc", "-mcpu=cortex-m7", "-mthumb", "-mfpu=fpv5-d16", "-mfloat-abi=hard", "-std=gnu11", "-O2", "-g",
                    "-Wall", "-Wextra", "-Werror", "-DSTM32F767xx", f"-I{REPO}", f"-I{HERE}", f"-I{CHIP}/Device/ST/STM32F7xx/Include",
                    f"-I{CHIP}/Include", REPO / "platform/can/can_f7.c", REPO / "platform/can/can_tx.c", HERE / "can_scenarios.c", stubs,
                    "-nostartfiles", "-Wl,-Ttext=0x08000000,-Tdata=0x20000000,-e,can_scenario", "--specs=nano.specs", "-o", elf], check=True)
    return elf


class Chip:
    def __init__(self, elf):
        e = ELFFile(open(elf, "rb"))
        self.sym = {s.name: s["st_value"] for s in e.get_section_by_name(".symtab").iter_symbols() if s.name}
        self.can, self.regs = CAN(), {}
        u = self.uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS)
        u.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M7)
        u.mem_map(0x08000000, 0x200000)
        u.mem_map(0x20000000, 0x80000)
        u.mem_map(0xE0000000, 0x100000)
        for g in e.iter_segments():
            if g["p_type"] == "PT_LOAD" and g["p_filesz"]:
                u.mem_write(g["p_vaddr"], g.data())
        u.mem_write(0xE000ED88, (0xF << 20).to_bytes(4, "little"))
        u.mmio_map(0x40000000, 0x100000, self.read, None, self.write, None)
        for n in BUS:
            a = self.sym["bus_" + n] & ~1
            u.hook_add(UC_HOOK_CODE, self.bus, n, a, a)

    def read(self, uc, o, size, _):
        a = 0x40000000 + o
        return self.can.read(a - BASE) if BASE <= a < BASE + 0x400 else self.regs.get(a, 0)

    def write(self, uc, o, size, v, _):
        a = 0x40000000 + o
        if BASE <= a < BASE + 0x400:
            assert self.regs.get(0x40023840, 0) >> 25 & 1, "CAN1 used without its clock"
            return self.can.write(a - BASE, v)
        if a == 0x40023820 and v >> 25 & 1:
            self.can.reset()
        self.regs[a] = v

    def frame_at(self, a):
        b = bytes(self.uc.mem_read(a, 16))
        return int.from_bytes(b[:4], "little"), b[13], b[14], b[12], b[4:12]

    def bus(self, uc, address, size, name):
        r = [uc.reg_read(x) for x in (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2)]
        c, answer = self.can, 0
        if name == "reset":
            c.blocked = False
            c.reset()
        elif name == "blocked":
            c.blocked = bool(r[0] & 1)
        elif name == "off":
            c.bus_off(r[0] & 1)
        elif name == "errors":
            c.errors(*r)
        elif name == "frame":
            c.arrive(*self.frame_at(r[0]))
        elif name == "frame_late":
            c.late = self.frame_at(r[0])
        elif name == "talking":
            c.on_wire.add(r[0])
        elif name == "end":
            c.end(r[0], (TXOK, ALST, TERR)[r[1]])
        elif name == "wants":
            answer = c.wants()
        elif name == "mailbox":
            ident, ext, remote, dlc, data = c.message(r[0])
            uc.mem_write(r[1], ident.to_bytes(4, "little") + data + bytes((dlc, ext, remote)))
        elif name == "interrupt":
            answer = int(c.interrupt())
        uc.reg_write(UC_ARM_REG_R0, answer)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))

    def call(self, name, *args):
        u = self.uc
        u.reg_write(UC_ARM_REG_SP, 0x2007E000)
        u.reg_write(UC_ARM_REG_LR, END | 1)
        for reg, v in zip((UC_ARM_REG_R0, UC_ARM_REG_R1), args):
            u.reg_write(reg, v)
        u.emu_start(self.sym[name] | 1, END, count=2_000_000)
        assert u.reg_read(UC_ARM_REG_PC) == END, f"{name} did not end"
        return u.reg_read(UC_ARM_REG_R0)


def main():
    chip = Chip(build(Path(sys.argv[1]).resolve()))
    count = int.from_bytes(chip.uc.mem_read(chip.sym["can_scenario_count"], 4), "little")
    bad = [(i, line) for i in range(count) if (line := chip.call("can_scenario", i))]
    for i, line in bad:
        print(f"FAIL scenario {i}: can_scenarios.c:{line}")
    if not bad:
        print(f"PASS CAN driver as ARM code in an emulated chip: {count} scenarios")
    return bool(bad)


sys.exit(main())
