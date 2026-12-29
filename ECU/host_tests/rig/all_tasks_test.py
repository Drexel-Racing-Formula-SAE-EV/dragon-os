#!/usr/bin/env python3
# Author: Mahad Faisal (2026)
"""All 12 ECU tasks run for ten simulated minutes, and the files on the SD card are whole.
usage: all_tasks_test.py <rig binary built with RIG_ALL=1> [seconds]"""
import os, re, struct, subprocess, sys, tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[3] / 'Tools/logs'))
from decode_can_log import HEADER_SIZE, RECORD

rig, seconds = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 600
# How often each task has to get the processor in a second, at least. The command line gets a
# question every 5 s, and messages that arrive together wake the receive task once.
RATE = {'CLI task': .19, 'RTD task': 50, 'ERROR task': 100, 'CANBus Task': 100, 'CAN receive': 60, 'BSE task': 100,
        'APPS task': 500, 'BPPC task': 100, 'ACC task': 50, 'Dashboard task': 25, 'COOL task': 4.9, 'SD logger': 45}
failed = []
def check(what, ok, shown=''):
    print(('  ' if ok else '!!') + f' {what} {shown}')
    if not ok: failed.append(what)

def files_on(image):
    """The files in the root folder of a FAT16 or FAT32 card."""
    u16, u32 = (lambda at: struct.unpack_from('<H', image, at)[0]), (lambda at: struct.unpack_from('<I', image, at)[0])
    start = 0 if image[0x36:0x39] == b'FAT' or image[0x52:0x55] == b'FAT' else u32(0x1BE + 8) * 512
    cluster = image[start + 13] * 512; fat = start + u16(start + 14) * 512
    entries = u16(start + 17); fat_size = u16(start + 22) or u32(start + 36)
    root = fat + image[start + 16] * fat_size * 512; data = root + entries * 32
    wide = entries == 0
    def chain(n):
        out = bytearray()
        while 2 <= n < (0x0FFFFFF8 if wide else 0xFFF8):
            at = data + (n - 2) * cluster; out += image[at:at + cluster]
            n = u32(fat + 4 * n) & 0x0FFFFFFF if wide else u16(fat + 2 * n)
        return bytes(out)
    folder = chain(u32(start + 44)) if wide else image[root:data]
    out = {}
    for at in range(0, len(folder), 32):
        e = folder[at:at + 32]
        if e[0] == 0: break
        if e[0] == 0xE5 or e[11] & 0x18: continue
        name = e[:8].decode('ascii').rstrip() + '.' + e[8:11].decode('ascii').rstrip()
        first, size = struct.unpack_from('<H', e, 26)[0] | (struct.unpack_from('<H', e, 20)[0] << 16 if wide else 0), struct.unpack_from('<I', e, 28)[0]
        out[name] = chain(first)[:size]
    return out

with tempfile.TemporaryDirectory() as tmp:
    card = Path(tmp) / 'card.img'
    run = subprocess.run([rig, '0'], capture_output=True, text=True, timeout=600,
                         env={**os.environ, 'RIG_TASKS': '1', 'RIG_CM_RESTART_MS': '0', 'RIG_END': str(seconds * 1000), 'RIG_CARD': str(card)})
    out = run.stdout
    if run.returncode: sys.exit(f'FAIL the simulation ended with {run.returncode}\n{out[-2000:]}{run.stderr}')
    files = files_on(card.read_bytes())
num = lambda pattern: [int(x) for x in re.search(pattern, out).groups()]

runs = {m[1]: (int(m[2]), int(m[3]), int(m[4])) for m in re.finditer(r'^task (.+), runs (\d+), late (\d+), skipped (\d+)$', out, re.M)}
for name, rate in RATE.items():
    n, late, skipped = runs.get(name, (0, 0, 0))
    check(name, n >= rate * (seconds - 2) and not late and not skipped, f'ran {n} times, late {late}')
check('no other tasks', set(runs) == set(RATE) | {'IDLE', 'Tmr Svc'})
check('the car drives to the end', 'RTD lost 0 | AIRs open 0 | recovers' in out)
check('no fault', num(r'hard (\d) soft (\d) startup (\d) cli (\d) heartbeat (\d) coolant (\d)') == [0] * 6)
on, longest = num(r'watchdog on (\d), longest wait (\d+)'); check('watchdog refreshed in time', on and longest <= 20, f'longest wait {longest} ms')
samples, fault = num(r'motion samples (\d+), fault (\d)'); check('motion sensor', samples > 99 * (seconds - 2) and not fault, f'{samples} samples')
shown, fault = num(r'dashboard bytes (\d+), fault (\d)'); check('dashboard', shown > 300 * seconds and not fault, f'{shown} bytes')
lost = num(r'received \d+ and \d+, lost (\d+) and (\d+)'); check('no received message lost', lost == [0, 0])
check('command line answers', out.count('RTD:4 throttle:') >= min(seconds // 5 - 4, 10))

active, rows, raw, events, dropped, errors = num(r'logger active (\d), rows (\d+), raw (\d+), events (\d+), dropped (\d+), write errors (\d+)')
check('logger', active and not dropped and not errors, f'{rows} rows, {raw} raw messages, {events} events')
check('SD card', num(r'checksum errors (\d+)') == [0], ', '.join(f'{n} {len(d)}' for n, d in sorted(files.items())))
table = next((d for n, d in files.items() if n.startswith('ECU')), b'').decode('ascii', 'replace').splitlines()
columns = next((i for i, l in enumerate(table) if l.count(',') > 20), 0)
written = table[columns + 1:]       # the last second may still wait in RAM
check('table on the card', len(written) >= 9.8 * (seconds - 4) and len({l.count(',') for l in table[columns:-1]}) == 1, f'{len(written)} rows')
messages = next((d for n, d in files.items() if n.startswith('CAN')), b'')[HEADER_SIZE:]
records = [RECORD.unpack_from(messages, i) for i in range(0, len(messages) - RECORD.size + 1, RECORD.size)]
gaps = sum(b[1] != a[1] + 1 for a, b in zip(records, records[1:]))
check('raw messages on the card', len(records) >= raw * (1 - 3 / seconds) and not gaps, f'{len(records)}, gaps {gaps}')
sys.exit('FAIL ' + ', '.join(failed) if failed else print(f'PASS all ECU tasks for {seconds} simulated seconds') or 0)
