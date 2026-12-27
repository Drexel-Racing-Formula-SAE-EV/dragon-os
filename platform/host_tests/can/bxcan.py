# Author: Mahad Faisal* (2026)
"""The STM32F767's CAN1 for an emulated chip: registers with their write-1-to-clear flags, mailboxes,
FIFOs of 3 messages, filters, bus-off and errors (RM0410, chapter 40). CAN.read and CAN.write are
the register accesses of the program, the other methods are what happens on the bus."""

BASE = 0x40006400
INRQ, SLEEP, NART = 1, 2, 1 << 4
TXOK, ALST, TERR = 2, 4, 8


class CAN:
    def __init__(self):
        self.blocked = False
        self.reset()

    def reset(self):
        self.mcr, self.msr, self.tsr, self.ier, self.esr, self.btr = 0x00010002, 0x0C02, 0x1C000000, 0, 0, 0x01230000
        self.box = [[0, 0, 0, 0] for _ in range(3)]
        self.fifo, self.full, self.overrun = [[], []], [0, 0], [0, 0]
        self.on_wire, self.abort, self.late = set(), set(), None
        self.fmr, self.fm, self.fs, self.ff, self.fa = 0x2A1C0E01, 0, 0, 0, 0
        self.bank = [[0, 0] for _ in range(28)]
        self.sent = []

    def _mode(self):
        self.msr = (self.msr | 2) if self.mcr & SLEEP and not self.mcr & INRQ else self.msr & ~2
        if self.mcr & INRQ:
            self.msr |= 1
        elif not self.blocked:
            self.msr &= ~1

    # -- registers
    def read(self, o):
        self._mode()
        if o in (0x0C, 0x10):
            f = (o - 0x0C) // 4
            return len(self.fifo[f]) | self.full[f] << 3 | self.overrun[f] << 4
        if 0x180 <= o < 0x1B0:
            return self.box[(o - 0x180) // 16][(o % 16) // 4]
        if 0x1B0 <= o < 0x1D0:
            f, r = (o - 0x1B0) // 16, (o % 16) // 4
            if r == 3 and self.late:            # the last read of a message
                late, self.late = self.late, None
                self.arrive(*late)
            if not self.fifo[f]:
                return 0
            ident, ext, remote, dlc, data = self.fifo[f][0]
            return [(ident << 3 | 4 if ext else ident << 21) | remote << 1, dlc,
                    int.from_bytes(data[:4], "little"), int.from_bytes(data[4:], "little")][r]
        if 0x240 <= o < 0x320:
            return self.bank[(o - 0x240) // 8][(o % 8) // 4]
        return {0x00: self.mcr, 0x04: self.msr, 0x08: self.tsr, 0x14: self.ier, 0x18: self.esr, 0x1C: self.btr,
                0x200: self.fmr, 0x204: self.fm, 0x20C: self.fs, 0x214: self.ff, 0x21C: self.fa}[o]

    def write(self, o, v):
        if o == 0x00:
            self.mcr = v
            self._mode()
        elif o == 0x04:
            self.msr &= ~(v & 0x1C)
        elif o == 0x08:
            for i in range(3):
                if v >> 8 * i & 1:
                    self.tsr &= ~(0xF << 8 * i)
                if v >> 8 * i & 0x80 and self.box[i][0] & 1:
                    if i in self.on_wire:
                        self.abort.add(i)
                    else:
                        self._done(i, 0)
        elif o in (0x0C, 0x10):
            f = (o - 0x0C) // 4
            self.full[f] &= ~(v >> 3 & 1)
            self.overrun[f] &= ~(v >> 4 & 1)
            if v & 0x20 and self.fifo[f]:
                self.fifo[f].pop(0)
        elif o == 0x14:
            self.ier = v
        elif o == 0x18:
            self.esr = self.esr & ~0x70 | v & 0x70
        elif o == 0x1C:
            assert self.msr & 1, "bit timing written outside of the set-up mode"
            self.btr = v
        elif 0x180 <= o < 0x1B0:
            i, r = (o - 0x180) // 16, (o % 16) // 4
            assert self.tsr >> 26 + i & 1, "mailbox written while it is in use"
            self.box[i][r] = v
            if r == 0 and v & 1:
                self.tsr &= ~(1 << 26 + i | 0xF << 8 * i)      # a new request also clears the old result
        elif o == 0x200:
            self.fmr = v
        elif o == 0x21C:
            self.fa = v
        elif 0x240 <= o < 0x320:
            i = (o - 0x240) // 8
            assert self.fmr & 1 or not self.fa >> i & 1, "active filter bank written"
            self.bank[i][(o % 8) // 4] = v
        elif o in (0x204, 0x20C, 0x214):
            assert self.fmr & 1, "filter mode written outside of the filter set-up"
            setattr(self, {0x204: "fm", 0x20C: "fs", 0x214: "ff"}[o], v)
        else:
            raise AssertionError(f"write to CAN1+0x{o:X}")

    def _done(self, i, flags):
        self.box[i][0] &= ~1
        self.tsr |= (1 | flags) << 8 * i | 1 << 26 + i
        self.on_wire.discard(i)
        self.abort.discard(i)

    # -- the bus
    def message(self, i):
        """(id, ext, remote, dlc, data) in a mailbox"""
        tir, tdtr, low, high = self.box[i]
        ext = tir >> 2 & 1
        return tir >> 3 if ext else tir >> 21, ext, tir >> 1 & 1, tdtr & 15, low.to_bytes(4, "little") + high.to_bytes(4, "little")

    def wants(self):
        return sum(1 << i for i in range(3) if self.box[i][0] & 1)

    def end(self, i, flags):
        """The message of a mailbox went out (TXOK), lost to another (ALST) or failed (TERR)"""
        if not self.box[i][0] & 1:
            return
        if flags == TXOK:
            self.sent.append(self.message(i))
        elif not self.mcr & NART and i not in self.abort:
            self.on_wire.discard(i)
            return
        self._done(i, flags)

    def route(self, ident, ext, remote):
        """The FIFO of a message, None: no filter takes it"""
        narrow = (ident >> 18 if ext else ident) << 5 | remote << 4 | ext << 3 | (ident >> 15 & 7 if ext else 0)
        wide = (ident << 3 | 4 if ext else ident << 21) | remote << 1
        for want_wide, want_list in ((1, 1), (1, 0), (0, 1), (0, 0)):
            for i, (a, b) in enumerate(self.bank[:14]):
                if not self.fa >> i & 1 or (self.fs >> i & 1, self.fm >> i & 1) != (want_wide, want_list):
                    continue
                if want_wide:
                    hit = wide in (a & ~1, b & ~1) if want_list else not (wide ^ a) & b & ~1
                elif want_list:
                    hit = narrow in (a & 0xFFFF, a >> 16, b & 0xFFFF, b >> 16)
                else:
                    hit = any(not (narrow ^ x) & x >> 16 for x in (a, b))
                if hit:
                    return self.ff >> i & 1
        return None

    def arrive(self, ident, ext, remote, dlc, data):
        f = self.route(ident, ext, remote)
        if f is None or self.msr & 3:
            return
        if len(self.fifo[f]) == 3:
            self.overrun[f] = 1
            self.fifo[f][2] = (ident, ext, remote, dlc, data)
            return
        self.fifo[f].append((ident, ext, remote, dlc, data))
        if len(self.fifo[f]) == 3:
            self.full[f] = 1

    def bus_off(self, off):
        rising = off and not self.esr & 4
        self.esr = self.esr | 4 if off else self.esr & ~4
        if rising and self.ier >> 10 & 1:
            self.msr |= 4

    def errors(self, kind, sending, receiving):
        flags = (max(sending, receiving) > 95) | (max(sending, receiving) > 127) << 1
        news = flags & ~self.esr
        self.esr = self.esr & 4 | flags | kind << 4 | sending << 16 | receiving << 24
        if news & 1 and self.ier >> 8 & 1 or news & 2 and self.ier >> 9 & 1 or kind not in (0, 7) and self.ier >> 11 & 1:
            self.msr |= 4

    def interrupt(self):
        e, f = self.ier, self
        return bool(e & 1 and f.tsr & 0x010101
                    or e & 2 and f.fifo[0] or e & 4 and f.full[0] or e & 8 and f.overrun[0]
                    or e & 0x10 and f.fifo[1] or e & 0x20 and f.full[1] or e & 0x40 and f.overrun[1]
                    or e >> 15 & 1 and f.msr & 4)
