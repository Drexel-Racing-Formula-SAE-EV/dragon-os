# Test status of the shared code

As of 2026-12-27. The AMS and ECU firmware have previously undergone hardware bring-up and bench testing in their original repositories. The newly consolidated gimmick-os revision has passed software regression testing and CI, with integrated hardware validation pending. Until then, the car's firmware comes from DER26-AMS and DER26-ECU.

## Passed on a PC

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

The boards still use their own CAN drivers. The shared CAN driver needs a bench run of its own before it goes on the car.

## Small differences from the separate repositories

- ECU command line: up to 4 lines wait while a command runs. A line that is too long or has control characters is dropped whole, not cut. After a serial error the damaged line is dropped.
- ECU pump PWM is calculated in double, so it can move by 1 of 60,000 steps.
- A PWM output whose timer did not start refuses to be set. A pulse input with a failed start takes no captures.
- A coolant sensor without a reading reports NAN and count 0.
- An IMD or flow pulse that arrives while it is being read counts as new.
