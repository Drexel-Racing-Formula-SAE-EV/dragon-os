# Bundled FreeRTOS

`third_party/FreeRTOS` is FreeRTOS 11.3.1, unedited, one copy for both boards:

| Files | From |
|---|---|
| Kernel, `ARM_CM7/r0p1` port, `heap_4.c`, CMSIS-RTOS2 wrapper | [ST's stm32_mw_freertos](https://github.com/STMicroelectronics/stm32_mw_freertos), tag `v11.3.1_20261016`, commit `b2acad4f` |
| The port with memory protection (`ARM_CM4_MPU`, `mpu_wrappers_v2.c`), for one bench build of the ECU | the same |
| `cmsis_os2.h` 2.3.0 | [ARM's CMSIS_6](https://github.com/ARM-software/CMSIS_6), commit `840f74e1` |

A change to any of them fails CI, because the whole folder is pinned to

`SHA-256 f04f91f0630f6571e583986cd161eb6a046eea17ba6527ad0dfaf9f42927529a`

It is calculated over every file in sorted order, with its path and its bytes. Check it with:

```sh
python3 ci/scripts/check_freertos_provenance.py
```

An update of the kernel changes the hash and both version numbers in that script, in the same PR. Settings belong in the `board/Core/Inc/FreeRTOSConfig.h` of each board, never in these files.

Until December 2026 this was FreeRTOS 10.2 with one edit in `port.c` for the interrupt timing. The kernel now has hooks for it (`traceISR_ENTER` and others).

**`portYIELD_FROM_ISR()` also reports the end of an interrupt.** A handler that calls it must call it on every path, and must not call `task_cpu_irq_exit()` as well.

**CubeMX** still thinks the kernel is in `board/Middlewares`. If you generate code, it puts a second copy there: delete `board/Middlewares/Third_Party/FreeRTOS` again and keep the `.cproject` from git.
