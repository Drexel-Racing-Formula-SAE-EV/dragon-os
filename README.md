# gimmick-os

Firmware for the DER26 car, one repository for both boards.

| Folder | What is in it |
| --- | --- |
| `ECU/`, `AMS/` | One board each: tasks, logic, drivers, settings, host tests |
| `platform/` | Code both boards run, written once. It never includes a board's files |
| `can/` | Every CAN message, and the code generated from it |
| `sim/` | Battery and vehicle models |
| `Tools/` | Flashing, logs, live values |
| `ci/`, `docs/` | Builds, checks and guides, sorted by board |

Build: `bash ci/ams/build_release.sh wheels-up-60s out/ams` and `bash ci/ecu/build_release.sh wheels-up-60s out/ecu`

Test: `make -C AMS/host_tests ci`, `make -C ECU/host_tests ci` and `make -C platform/host_tests`
