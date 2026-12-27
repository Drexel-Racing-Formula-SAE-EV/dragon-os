# platform

Code that the AMS and the ECU both use, one copy. A board includes it with its path from the repo root, such as `#include "platform/lib/crc.h"`.

| Folder | What is in it | Needs the chip |
|---|---|---|
| `lib/` | checksums, limits, counters that don't wrap, byte order | no |
| `log/` | crash records, register check, run statistics | no |
| `health/` | what a board measures about itself: waits, late timers, processor time per task, call stack, supply, last events | yes |
| `cli/` | command line: lines in, bytes out, words, numbers | no |
| `hw/` | tick before FreeRTOS starts, code in fast memory | yes |
| `link/` | named values that a laptop can read, and the ones every board has | no |
| `boot/` | bootloader, image format, update link, and what the application does for it: confirm an image, restart into the bootloader | yes |
| `host_tests/` | tests that run on a PC | no |

Rules, checked by `ci/scripts/check_layers.py`:

- Nothing here includes a file from `AMS/` or `ECU/`. A board hands over what differs: pins, limits, callbacks.
- `lib/` and `log/` use no ST or FreeRTOS header, so `logic/` may use them.
- No limits and no fault decisions live here. Those stay with the board.
