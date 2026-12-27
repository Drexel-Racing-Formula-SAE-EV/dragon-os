# Code Organization

The firmware in `AMS/` is split into layers. ST HAL and CMSIS code stays under `AMS/board/`, FreeRTOS is in `third_party/` for both boards.

| Layer | Holds | May include |
|---|---|---|
| `app/` | tasks, app state, CLI, diagnostics, CAN update | everything below |
| `logic/` | the decisions, no hardware access | `logic/`, `platform/lib/`, `platform/log/`, `config/` |
| `drivers/` | chips and buses | `drivers/`, `board/`, `platform/`, `config/` |
| `board/` | pins, clocks, interrupts, CubeMX and vendor code | `platform/`, `config/` |
| `platform/` | code both boards use, one copy at the repo root, see [`platform/README.md`](../../platform/README.md) | nothing of a board |
| `config/` | pack size, build profile, task rates | nothing else |

`ci/scripts/check_layers.py` checks this table. Older includes that still break it are listed in `ci/ams/layer_exceptions.txt`. That list only gets shorter.

## Where new code goes

- A limit, filter, model or fault rule goes in `logic/`, in the folder for its subject.
- Code that talks to a chip, pin or bus goes in `drivers/`.
- A task, a CLI command or anything that ties parts together goes in `app/`.
- A number that describes the pack or the build goes in `config/`.
- Code that both boards need goes in `platform/`. It must not include anything from `AMS/` or `ECU/`.

See [`CODE_MAP.md`](CODE_MAP.md) for the files behind each job.
