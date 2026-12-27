# platform

Code that the AMS and the ECU both use, one copy. A board includes it with its path from the repo root, such as `#include "platform/lib/crc.h"`.

| Folder | What is in it | Needs the chip |
|---|---|---|
| `lib/` | checksums, limits, counters that don't wrap, byte order | no |
| `log/` | crash records, register check, run statistics | no |
| `health/` | what a board measures about itself: waits, late timers, processor time per task, call stack, supply, last events | yes |
| `cli/` | command line: lines in, bytes out, words, numbers | no |
| `hw/` | ADC reads, PWM outputs, pulse inputs, tick before FreeRTOS starts, code in fast memory | yes |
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

## Adding an analog sensor

1. Add a `sensor_t` in the board's `sensors.c`: name, unit, ADC input, possible counts, scaling.
2. Read it with `sensor_read()` in the task that needs it, and decide there what a bad reading means.

The scaling is `SENSOR_LINE` (between two points), `SENSOR_VOLTS` (behind a divider) or `SENSOR_THERMISTOR`. Two sensors that measure the same thing go through `sensor_read_pair()`, which also gives the gap between them.
