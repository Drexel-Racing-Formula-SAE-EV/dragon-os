# gimmick-os

[![AMS CI](https://github.com/Drexel-Racing-Formula-SAE-EV/gimmick-os/actions/workflows/ams-headless-ci.yml/badge.svg?branch=main)](https://github.com/Drexel-Racing-Formula-SAE-EV/gimmick-os/actions/workflows/ams-headless-ci.yml)
[![ECU CI](https://github.com/Drexel-Racing-Formula-SAE-EV/gimmick-os/actions/workflows/ecu-ci.yml/badge.svg?branch=main)](https://github.com/Drexel-Racing-Formula-SAE-EV/gimmick-os/actions/workflows/ecu-ci.yml)

The new consolidated monorepo for Drexel Electric Racing's vehicle control system. It holds the firmware for the two main controllers of our Formula SAE electric car, the vehicle controller (ECU) and the battery controller (AMS), written in C on FreeRTOS and STM32F767. The car has driven on earlier versions of this firmware.

The ECU reads the pedals and commands torque from the motor inverter over CAN. The AMS monitors every cell in the battery, estimates its charge and how much power it can give, and can cut the high voltage. The battery is designed as 5 segments of 15 cells in series, with 6 in parallel. The build is currently configured for 4 segments.

![System block diagram](docs/images/system.svg)

## Engineering highlights

- Torque goes through seven steps, and the last one reruns the checks when the CAN message is sent. An outdated battery limit or an inverter fault gives zero torque.
- An extended Kalman filter per battery segment estimates state of charge and internal resistance. A solver then finds the largest current that keeps cell voltage, charge and temperature in range over 0.1, 1, 10 and 30 s.
- Both boards share a bootloader with separate slots for the backup and the incoming image. The AMS is flashed over CAN through the ECU's USB port, and an image that keeps crashing at start-up is rolled back.
- CAN messages are defined in [`can/messages.toml`](can/messages.toml), which generates the C code, the CAN database (DBC) for PC tools and [`MESSAGES.md`](can/MESSAGES.md).
- In simulation, full pedal reaches 90 % of a 50 A battery limit in 0.37 s on average and peaks at 48.7 A, over 108 combinations of speed, voltage, efficiency and sensor delay. `make -C ECU/host_tests limiter-sim` reproduces it.
- All tasks are statically allocated.
- CI runs both applications against simulated cells, sensors, inverter and CAN faults, plus memory and undefined-behavior checkers, static analysis, the FreeRTOS kernel in QEMU, and the release builds.

## Where to look first

**Torque chain:** [`torque_chain.c`](ECU/logic/torque/torque_chain.c), steps listed in [`torque_chain.h`](ECU/logic/torque/torque_chain.h). No hardware or RTOS calls, so it runs as is in the host tests. See also the [ECU safety model](docs/ecu/SAFETY_MODEL.md).

![Torque path](docs/images/torque-path.svg)

**Battery estimation:** [`ams_soc_ekf.c`](AMS/logic/estimator/ams_soc_ekf.c) and [`ams_sop.c`](AMS/logic/power_limit/ams_sop.c). [`Tools/log_replay`](Tools/log_replay/README.md) feeds a CAN log from the car through the same code on a PC.

**Bootloader:** [`boot_core.c`](platform/boot/boot_core.c), flash map and protocol in [`dfu_shared.h`](platform/boot/dfu_shared.h), PC tool in [`derflash.py`](Tools/flash/derflash.py).

## When something fails

| Failure | Response |
| --- | --- |
| Throttle sensors disagree | Torque cut after 90 ms |
| Battery current reading lost | Torque cut after 0.4 s |
| Cell readings lost | Last current limit held for 1 s, then 0 A. High voltage off after 5 s |
| Overcurrent | High voltage off: 85 A for 500 ms, 120 A for 100 ms, 240 A for 40 ms |
| Firmware hangs | Watchdog reset, ECU after 2 s, AMS after 5 s |
| New firmware keeps crashing | Previous image restored on the third crash |

These are the settings of the driving build for test days, which tolerates short dropouts so that the log shows what caused them. The stricter settings are one switch away. Both are listed side by side for the [ECU](docs/ecu/TEST_RELAXED.md) and the [AMS](docs/ams/TEST_RELAXED.md).

## On the car

The car has driven on its own wheels with this firmware's earlier versions, from the original [DER26-AMS](https://github.com/Drexel-Racing-Formula-SAE-EV/DER26-AMS) and [DER26-ECU](https://github.com/Drexel-Racing-Formula-SAE-EV/DER26-ECU) repositories. A wheels-up run followed on December 22, 2026 with the battery, the inverter and both boards.

Bench results:

- AMS with 4 cell monitor boards: all 60 cell voltages read after each of 5 resets, all 96 temperatures in 103 polls, 20,488 SPI transfers with 0 errors ([record](docs/ams/bench/evidence/BENCH_PROFILE4_RELEASE.md))
- Bootloader on both boards: update, rollback, power cut mid-update

The merged gimmick-os revision passes the regression tests and CI. On-car validation of the merge is pending, see [TEST_STATUS.md](docs/TEST_STATUS.md).

## Layout

| Folder | Contents |
| --- | --- |
| `ECU/`, `AMS/` | Board code: tasks, logic, drivers, settings, host tests |
| `platform/` | Shared code: CAN driver, bootloader, command line, sensors, crash log ([README](platform/README.md)) |
| `can/` | Message definitions and generated code |
| `sim/` | Battery and vehicle models, software- and hardware-in-the-loop tests ([README](sim/README.md)) |
| `Tools/` | Flashing, log decoding, live values |
| `ci/`, `docs/` | Build scripts, checks, docs per board ([ECU](docs/ecu/ARCHITECTURE.md), [AMS](docs/ams/ARCHITECTURE.md)) |

## Build and test

Needs gcc, make, Python 3 and `arm-none-eabi-gcc`.

```sh
make -C AMS/host_tests ci
make -C ECU/host_tests ci
make -C platform/host_tests

bash ci/ams/build_release.sh wheels-up-60s out/ams
bash ci/ecu/build_release.sh wheels-up-60s out/ecu
```

Written mostly by Mahad Faisal, on top of earlier DER firmware by Cole Bardin, Brendan Hoag and others. Full credits: [ECU](docs/ecu/ATTRIBUTION.md), [AMS](docs/ams/ATTRIBUTION.md).

[MIT license](LICENSE). Vendor code keeps its own license.
