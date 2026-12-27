# Test status of the shared code

As of 2026-12-27. The AMS and ECU firmware have previously undergone hardware bring-up and bench testing in their original repositories. The newly consolidated gimmick-os revision has passed software regression testing and CI, with integrated hardware validation pending. Until then, the car's firmware comes from DER26-AMS and DER26-ECU.

## Passed on a PC, before the shared CAN driver was added

- `make ci` of `AMS/host_tests` and `ECU/host_tests`, and all tests of `platform/host_tests`
- Both boards on the real FreeRTOS kernel with an emulated processor, `platform/host_tests/kernel/run.sh`
- AMS fault rig against the code before sharing: 142 runs in each of 3 builds (wheels-up, relaxed, drive), the same output in all
- Release builds: AMS wheels-up-60s, ECU wheels-up-60s and drive-60s

## Still to run on the consolidated revision

- [ ] ECU fault rig against the code before sharing, for all parts together. The sensor and output part alone was the same.
      `python3 ECU/host_tests/rig/compare_builds.py <DER26-ECU style checkout of tag platform-base>/ECU ECU`
- [ ] The other build presets with all parts together
- [ ] The CubeIDE projects after the folder changes
- [ ] CI on GitHub for this repository, and a release

On a board:

- [ ] Both boards start, `dfu id` and `dfu` work, and a new image is confirmed after 5 s (`dfu id` says `confirmed:1`)
- [ ] Command line: a long report, `stop` during it, pasted lines, on both boards and through `ams` on the ECU
- [ ] CPU time per task on both boards
- [ ] Live values: `der list` on both boards
- [ ] Each fan alone and the coolant pump at 0, 50 and 100 %, SSA light on and off
- [ ] `imd`: frequency, duty, and invalid within 250 ms after unplugging the signal
- [ ] Pedal, brake and pack current counts as before, coolant pressure, temperatures and flow

## Shared CAN driver and generated messages

Both boards use `platform/can` now, and the ECU and AMS pack and read their messages with code generated from `can/messages.toml`. The code compiles in all 6 build presets, and all PC tests and both fault rigs compile. **None of the tests have run on this combination.** Before it goes on the car, it needs the PC tests and a bench run.

Passed on earlier versions only: `can_test` on a PC and in an emulated chip, before the AMS moved over, and the ECU driver tests, before the last message changes.

On a PC:

- [ ] `make -C platform/host_tests`, which now has `can_test`, and `can_test` in the emulated chip
- [ ] `make ci` in `AMS/host_tests` and `ECU/host_tests`. The CAN tests on both boards are rewritten for the new driver, so a failure can be in the test
- [ ] Both CAN fuzz tests, `make can-fuzz-test` on each board
- [ ] Both fault rigs against tag `platform-base`. The output has to be the same
- [ ] Generated messages against the old hand-written code, byte for byte: 0x684 to 0x68A, 0x6F0, cell info, chip resets
- [ ] `ci/scripts/check_layers.py` and `check_project_structure.sh`

On the bench, both boards on one bus:

- [ ] `der list` on both boards: no CAN errors, and every message arrives at its usual rate
- [ ] Unplug and short the bus for 0.5 s and for 3 s: same reaction as the current firmware, and both boards come back
- [ ] Switch the boards on in both orders, and one board alone
- [ ] Charger at 250 kbit/s
- [ ] Full load with logger and live values for 10 minutes. The counts of lost messages must stay 0

A lost message holds ECU torque off, as before. ST's driver could miss a loss and the new one counts every loss, so torque can drop in a rare case where it does not today.

Still by hand: the logger messages 0x690 to 0x6C0 on both boards, and the IDs in `ECU/drivers/ams_link/ams.h` and `Tools/dashboard_logger`.

## Small differences from the separate repositories

- ECU command line: up to 4 lines wait while a command runs. A line that is too long or has control characters is dropped whole, not cut. After a serial error the damaged line is dropped.
- ECU pump PWM is calculated in double, so it can move by 1 of 60,000 steps.
- A PWM output whose timer did not start refuses to be set. A pulse input with a failed start takes no captures.
- A coolant sensor without a reading reports NAN and count 0.
- An IMD or flow pulse that arrives while it is being read counts as new.
