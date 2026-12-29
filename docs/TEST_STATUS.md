# Test status of the shared code

As of 2026-12-27. The AMS and ECU firmware have previously undergone hardware bring-up, bench testing and on-car driving in their original repositories. The newly consolidated gimmick-os revision has passed software regression testing and CI, with integrated hardware validation pending. Until then, the car's firmware comes from DER26-AMS and DER26-ECU.

## Passed on a PC, with all parts and the shared CAN driver

- `make ci` of `AMS/host_tests` and `ECU/host_tests` with both CAN fuzz tests, and all tests of `platform/host_tests`
- Both boards on the real FreeRTOS kernel with an emulated processor, `platform/host_tests/kernel/run.sh`
- The CAN driver as ARM code in an emulated chip, `platform/host_tests/can/emulate.py`, 20 scenarios
- AMS fault rig against the code before sharing: 142 runs in each of 3 builds (wheels-up, relaxed, drive), the same output in all
- ECU fault rig against tag `platform-base`: 298 runs in each of 10 builds, every inverter message the same
- Release builds of all 6 presets and the ECU bench build
- Structure and layer checks
- With the generated logger messages, fault timer, watchdog, events in flash and stack check: all of the above again, the memory checkers and analyzers. Both rigs gave the same output, 3 AMS and 6 ECU builds. They don't cover the flash writes or the ECU cooling task
- One FreeRTOS folder and `ci/scripts/build_common.sh`: the images of all 6 presets, of the default ECU build, the ECU build with the contained logger and an AMS bench build are byte for byte the same as before, with commit, time, source hash and the FreeRTOS path in texts held equal
- Both fault rigs on the real FreeRTOS with simulated time (`sim/kernel`) in place of their own small scheduler. ECU: the same result in all 74 scenarios, 4 builds. AMS: the same outcome for every fault, 4 builds, and trip times within the spread of 40 random runs per fault. Random runs with late tasks take another course, because a late task now blocks in the kernel
- All 12 ECU tasks on a PC (`make -C ECU/host_tests all-tasks`), started by the real `app_create()`, with the real interrupt handlers, data logger and file system on a simulated SD card. Ten simulated minutes without a fault, a late task or a lost message, and complete log files. The 74 fault scenarios end as with the 6 tasks that the fault rig runs, in 4 builds. Not in it: `main()` and the CubeMX set-up, flash writes, the update over USB, and how long the code itself takes

## Still to run on the consolidated revision

- [ ] The CubeIDE projects after the folder changes. The kernel is now the linked folder `third_party`: import both projects again, then a clean build of each
- [ ] A release from GitHub. Its CI passes since 04078d3

On a board:

- [ ] Both boards start, `dfu id` and `dfu` work, and a new image is confirmed after 5 s (`dfu id` says `confirmed:1`)
- [ ] Command line: a long report, `stop` during it, pasted lines, on both boards and through `ams` on the ECU
- [ ] CPU time per task on both boards
- [ ] Live values: `der list` on both boards
- [ ] Each fan alone and the coolant pump at 0, 50 and 100 %, SSA light on and off
- [ ] `imd`: frequency, duty, and invalid within 250 ms after unplugging the signal
- [ ] Pedal, brake and pack current counts as before, coolant pressure, temperatures and flow

## Shared CAN driver and generated messages

Both boards use `platform/can` now, and the ECU and AMS pack and read their messages with code generated from `can/messages.toml`. Before it goes on the car, it needs a bench run.

On a PC:

- [ ] Generated messages against the old hand-written code, byte for byte: 0x684 to 0x68A, 0x6F0, cell info, chip resets

On the bench, both boards on one bus:

- [ ] `der list` on both boards: no CAN errors, and every message arrives at its usual rate
- [ ] Unplug and short the bus for 0.5 s and for 3 s: same reaction as the current firmware, and both boards come back
- [ ] Switch the boards on in both orders, and one board alone
- [ ] Charger at 250 kbit/s
- [ ] Full load with logger and live values for 10 minutes. The counts of lost messages must stay 0

A lost message holds ECU torque off, as before. ST's driver could miss a loss and the new one counts every loss, so torque can drop in a rare case where it does not today.

The AMS logger messages (0x690 to 0x6CA) are generated from the same list, for both boards and for the PC tools (`Tools/logs/can_list.py`). Compared with the hand-written code on a PC:

- AMS packing: 6,170,195 messages of 20,000 random states, every byte the same
- ECU reading: 1,200,000 random messages, the same state after each
- Log decoder: 523,720 random messages, the same output for every page the boards send

The number that tells whether two boards have the same list changed once with this. A new board next to an old one shows the "different lists of messages" warning in `der`, although the bytes are the same.

Still by hand: the fault snapshot 0x6CB, which is a stream of bits, and the IDs in `ECU/drivers/ams_link/ams.h` and `Tools/dashboard_logger`.

## Timers, watchdog, events in flash, free stack

Passed on a PC: the tests of `platform/host_tests`, `make ci` of both boards, the kernel tests, all 6 presets and the ECU bench build. Both fault rigs give the same output as before: 1,217 runs in 7 builds (AMS wheels-up, drive, relaxed; ECU wheels-up, drive, current model, relaxed). The rigs don't run the flash writes or the ECU cooling task.

On the bench:

- [ ] Watchdog: `tasks` and the crash list are quiet for 10 minutes, then halt one task on each board: it resets after 2 s (ECU) and 5 s (AMS)
- [ ] AMS: cause a fault, wait 5 s, switch the power off and on: `fault events` lists it with the earlier run
- [ ] ECU without SD card: the same with `crash events`. With a card that logs, nothing new is there
- [ ] ECU: `crash events` after `ams flash` of a drive image, and `ams flash` after 20 power cycles without a card: the image is still good
- [ ] No late cycles in the timing log while events are written
- [ ] `tasks` on the ECU: no low stack, no `STACK_LOW` in EVT###.CSV

## Small differences from the separate repositories

- Both boards keep their events in flash at 0x081E0000 now. A start that has to erase the place takes up to 4 s longer. That is rare: only when the place is nearly full.

- ECU command line: up to 4 lines wait while a command runs. A line that is too long or has control characters is dropped whole, not cut. After a serial error the damaged line is dropped.
- ECU pump PWM is calculated in double, so it can move by 1 of 60,000 steps.
- A PWM output whose timer did not start refuses to be set. A pulse input with a failed start takes no captures.
- A coolant sensor without a reading reports NAN and count 0.
- An IMD or flow pulse that arrives while it is being read counts as new.
