# Code Organization

Each source file sits next to its header, in the folder for its layer. The firmware is in `ECU/`, and the folders below are inside it. Includes use the path from `ECU/`, such as `#include "logic/torque/ecu_torque_clamp.h"`, so an include shows which layer it reaches into. The AMS uses the same layers.

## Layers

| Folder | Job | May use |
| --- | --- | --- |
| `app/` | Decides when things run: tasks, app state, command line, logging, updates | everything |
| `logic/` | Decides what to do: numbers in, numbers out | `platform/lib/`, `platform/log/`, `config/` |
| `drivers/` | Talks to one part each and reports what it sees | `board/`, `platform/`, `config/` |
| `board/` | Pins, clocks, startup, ST and FreeRTOS code | `platform/`, `config/` |
| `platform/` | Code both boards use, one copy at the repo root | nothing of a board |
| `config/` | Build settings and limits | nothing |

`logic/` also stays free of ST and FreeRTOS headers, so it can run on a PC.

`ci/scripts/check_layers.py` checks these rules in CI. The few files that still break them are listed in `ci/ecu/layer_exceptions.txt`. Remove lines from that list as files get split. Don't add any.

## `app/`

- `app.c`, `app.h`: shared app state, startup and the safe-output function.
- `board.c`, `board.h`: creates every device the ECU uses, with its pins. The pedal calibration is in `config/settings.toml`.
- `cli.c`: serial terminal input and output.
- `cli/`: the terminal commands, one file per topic: `status`, `ams`, `drive`, `storage` and `cooling`. The list of all commands is in `tasks/cli_task.c`.
- `tasks/`: one file per FreeRTOS task: `apps`, `bse`, `bppc`, `rtd`, `canbus`, `can_rx`, `cool`, `dashboard`, `cli`, `error` and `acc`.
- `logging/`: the SD card log.
- `update/`: flashing the ECU, and flashing the AMS through the ECU.

## `logic/`

- `pedals/`: pedal events.
- `torque/`: the steps from pedal to inverter command (`torque_chain.c`), pack-current model and calibration, torque clamp, characterization limiter, residual monitor.
- `faults/`: safety checks and fault timing.
- `cooling/`: pump control.

## `drivers/`

- `cm200.c`: inverter messages.
- `canbus.c`: the CAN peripheral.
- `can_rx_queue.c`: received messages between the interrupt and `can_rx_task.c`.
- `ams_link/`: what the ECU receives from the AMS.
- `sensors/`: pedals and brakes (`poten`, `pressure_sensor`, `map`), and the IMU (`mpu6050`). The coolant sensors are rows in `board/sensors.c`, read by `platform/sensor`. Coolant flow and the pump use `platform/hw/pulse_in` and `platform/hw/pwm`, with their pins in `app/board.c`.
- `outputs/`: PWM and dashboard.
- `storage/`: SD card service and clock.

## `board/`

STM32CubeIDE and CubeMX own this folder. Open or import `ECU/board/` itself, not the repo root. The code folders above show up in the project as linked folders. `stm32f767.c` holds the peripheral handles and mutexes.

## `platform/`

One copy at the repo root for both boards. What is in it: [`platform/README.md`](../../platform/README.md). It must not include anything from `ECU/` or `AMS/`.
