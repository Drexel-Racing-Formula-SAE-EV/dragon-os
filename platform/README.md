# platform

Code that the AMS and the ECU both use, one copy. A board includes it with its path from the repo root, such as `#include "platform/lib/crc.h"`.

| Folder | What is in it | Needs the chip |
|---|---|---|
| `lib/` | checksums, limits, counters that don't wrap, byte order, "has this lasted long enough" | no |
| `log/` | crash records, events for the flash, register check, run statistics | no |
| `health/` | what a board measures about itself: waits, late timers, processor time per task, call stack, free stack, supply, last events; crashes and events in flash | yes |
| `cli/` | command line: lines in, bytes out, words, numbers | no |
| `hw/` | ADC reads, PWM outputs, pulse inputs, watchdog, flash writes, tick before FreeRTOS starts, code in fast memory | yes |
| `sensor/` | analog sensors: one constant for each, a value and a state for every reading | yes |
| `link/` | named values that a laptop can read, and the ones every board has | no |
| `boot/` | bootloader, image format, update link, and what the application does for it: confirm an image, restart into the bootloader | yes |
| `host_tests/` | tests that run on a PC | no |

Rules, checked by `ci/scripts/check_layers.py`:

- Nothing here includes a file from `AMS/` or `ECU/`. A board hands over what differs: pins, limits, callbacks.
- `lib/` and `log/` use no ST or FreeRTOS header, so `logic/` may use them.
- No limits and no fault decisions live here. Those stay with the board.

## ADC, PWM, pulse input

The board describes each pin with a constant, in its own files:

```c
static const pwm_pin_t COOL_PUMP = { &htim4, TIM_CHANNEL_3, 59999u, PWM_KEEP };
```

Where the two boards behave differently, the constant says so:

| | ECU | AMS |
|---|---|---|
| PWM is given something that is not a number | keeps its value, the call fails (`PWM_KEEP`) | goes to 0 % (`PWM_OFF`) |
| ADC gives a reading but does not stop | failed reading | good reading (`stop_may_fail`) |
| ADC time-out | 10 ms | 5 ms |
| Last pulse too old | after 1000 ms (coolant flow) | after 250 ms (IMD) |

## Has this lasted long enough

`lib/hold_timer.h` replaces a "since" time and an "is running" flag. The first bad reading counts as 0 ms, a good one starts over:

```c
if(hold_timer(&low, volts < LIMIT, now, 500u)) ...
```

The limits stay in the board's code. Not switched to it on purpose, because they count differently: the AMS over-temperature check (its first hot reading counts as a full period), checks of how old a reading is, and "quiet for long enough" checks.

## Watchdog

`hw/watchdog.h` starts and feeds it. The AMS uses `watchdog_start()`, which never waits, with 5 s, the ECU `watchdog_start_now()` with 2 s. What stops the feeding is in `ams_watchdog.c` and the ECU's error task.

## What survives a power-off

| | AMS | ECU |
|---|---|---|
| Crashes, 0x08010000 | `fault crashes` | `crash` |
| Events, 0x081E0000 | `fault events` | `crash events` |
| Timelines | flash, 0x08180000 | SD card |

Each word stops the core for up to 0.1 ms, so events are written only when that can't matter: on the AMS while BMS_OK is low, on the ECU while it isn't ready to drive and the SD card doesn't log. Until then the newest 64 (AMS) or 128 (ECU) wait in RAM, and a power-off in that time loses them. The place holds about 8,000 events, at most 1,024 of one run. A start that finds it nearly full erases it, up to 4 s. With one flash bank, loading an AMS image over 256 KB for `ams flash` by ST-LINK erases the ECU's events, and while such an image is there the ECU stops saving when the place is full.

## Free stack

`health/task_stack.h` finds tasks that are close to the end of their stack. The AMS keeps its limits and what they lead to. The ECU looks at one task every 0.2 s and only shows (`tasks`) and logs (`STACK_LOW`) fewer than 64 free words.

## Adding an analog sensor

1. Add a `sensor_t` in the board's `sensors.c`: name, unit, ADC input, possible counts, scaling.
2. Read it with `sensor_read()` in the task that needs it, and decide there what a bad reading means.

The scaling is `SENSOR_LINE` (between two points), `SENSOR_VOLTS` (behind a divider) or `SENSOR_THERMISTOR`. Two sensors that measure the same thing go through `sensor_read_pair()`, which also gives the gap between them.
