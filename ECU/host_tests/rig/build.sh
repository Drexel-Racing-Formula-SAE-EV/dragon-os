#!/usr/bin/env bash
# Author: Mahad Faisal (2026)
# RIG_BUILD=drive builds the 60S driving profile instead of wheels-up.
# RIG_BUILD=model builds the 75S vehicle profile, whose battery step is the current model, with
# the calibration of power/torque_clamp_test.c. The real one doesn't exist yet.
# RIG_RELAXED=1 builds the test version, docs/ecu/TEST_RELAXED.md.
# RIG_ALL=1 builds all 12 tasks with the real start-up code on the simulated board, sim/ecu.
# Build the ECU rig, or a test on top of it: rig/build.sh [ECU root] [output] [source]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; root="$(realpath "${1:-$here/../..}")"; out="${2:-$here/../build/ecu_rig}"; mkdir -p "$(dirname "$out")"
car="-DECU_WHEELS_UP_60S=1 -DECU_WHEELS_UP_CHARACTERIZATION=1"; [[ "${RIG_BUILD:-}" != drive ]] || car="-DECU_DRIVE_60S=1 -DECU_CURRENT_LIMITER_VALIDATED=1 -DECU_INVERTER_RESTART_VALIDATED=1"
segments=4; extra=(); [[ "${RIG_BUILD:-}" != model ]] || { segments=5; extra=("$here/model_calibration.c")
  car="-DRIG_MODEL -DECU_CURRENT_MODEL_VALIDATED=1 -DECU_CURRENT_RESIDUAL_VALIDATED=1 -DECU_CURRENT_RESIDUAL_UNCERTAINTY_NEG_0P1A=100u -DECU_CURRENT_RESIDUAL_UNCERTAINTY_POS_0P1A=100u"; }
D="-DCHIP_SUPPLY_HOST_TEST -DECU_HOST_TEST=1 -DECU_BUILD_PROFILE=1 -DECU_AMS_SEGMENT_COUNT=$segments $car"
[[ "${RIG_RELAXED:-0}" != 1 ]] || D="$D -DECU_TEST_RELAXED=1"
# RIG_BROADCAST=1 builds with ECU_PI_BROADCAST, the values for a logger on the bus.
[[ "${RIG_BROADCAST:-0}" != 1 ]] || { D="$D -DECU_PI_BROADCAST=1"; extra+=("$root/app/can/ecu_broadcast.c"); }
[[ ! -f "$root/app/values_table.c" ]] || extra+=("$root/app/values_table.c" $(ls "$root"/{../platform/link,shared/values}/{board_,}values.c 2>/dev/null || true))  # not in versions before it
for f in BSPD_INTERFACE_3V3 CM200_CAN_CONTRACT AMS_POWER_CLAMP PINMAP APPS_CALIBRATION BSE_CALIBRATION DISCRETE_INPUTS COOLING RTOS_MEMORY WCET WATCHDOG SAFE_OUTPUTS AMS_PROTOCOL CAN_LOAD; do D="$D -DECU_${f}_VALIDATED=1"; done
if [[ "${RIG_ALL:-0}" == 1 ]]; then
  repo="$(realpath "$root/..")"; obj="$(mktemp -d)"; trap 'rm -rf "$obj"' EXIT
  board="$root/board"; hal="$board/Drivers/STM32F7xx_HAL_Driver/Inc"; fat="$board/Middlewares/Third_Party/FatFs/src"; os="$repo/third_party/FreeRTOS"
  D="${D/-DECU_HOST_TEST=1/}"
  D="$D -DRIG_ALL_TASKS -DUSE_HAL_DRIVER -DSTM32F767xx -DSD_SIM_CARD_ONLY -DSD_SIM_BLOCKS=524288u"
  I="-I$repo/sim/kernel -I$root -I$repo -I$board/Core/Inc -I$hal -I$hal/Legacy -I$board/Drivers/CMSIS/Device/ST/STM32F7xx/Include -I$board/Drivers/CMSIS/Include"
  I="$I -I$os/include -I$os/CMSIS_RTOS_V2 -I$board/FATFS/App -I$board/FATFS/Target -I$fat"
  src="$(find "$root"/{app,drivers,logic} -name '*.c') $(ls "$board"/*.c "$board"/FATFS/*/*.c "$fat"/{diskio,ff,ff_gen_drv}.c "$fat"/option/syscall.c)
    $board/Core/Src/stm32f7xx_it.c $board/Core/Src/freertos.c $(find "$repo"/platform/{can,cli,health,hw,lib,link,log,sensor} "$repo"/platform/boot/dfu_*.c -name '*.c' |
      grep -Ev '/(can_f7|call_stack|crash_flash|pre_kernel_tick|adc|interrupts_off)\.c$')
    $repo/sim/kernel/sim_kernel.c $os/list.c $os/queue.c $os/timers.c $os/event_groups.c $os/CMSIS_RTOS_V2/cmsis_os2.c
    $repo/sim/ecu/ecu_board.c $here/../storage/sd_card_sim.c $here/${3:-ecu_rig.c}"
  [[ "${RIG_BUILD:-}" != model ]] || src="$src $here/model_calibration.c"
  # -no-pie and the high start address: the code keeps addresses in 32 bits, and the chip's
  # own addresses from 0x08000000 to 0x60100000 are mapped as memory.
  printf '%s\n' $src | sort -u | xargs -P "$(nproc)" -I{} sh -c 'gcc -std=gnu11 -g -O2 -w -no-pie -fno-pie -ffunction-sections -fdata-sections \
    -include "$1"/sim/ecu/force_include.h $2 -iquote "$3" -c "$4" -o "$5/$(echo "$4" | tr / _).o"' sh "$repo" "$D $I" "$here/.." {} "$obj"
  gcc -no-pie "$obj"/*.o -lm -o "$out" -Wl,-Ttext-segment=0x60200000 \
    -Wl,--gc-sections,--wrap=osDelay,--wrap=osDelayUntil,--wrap=xTaskPeriodicDelay,--wrap=xQueueReceive
  exit
fi
# The kernel and its settings are always these, also for an older ECU. That one must not find
# anything else of this repo.
only="$(mktemp -d)"; trap 'rm -rf "$only"' EXIT; ln -s "$(realpath "$here/../../..")"/{sim,third_party} "$only"
K="$(realpath "$here/../../../third_party/FreeRTOS")"; S="$(realpath "$here/../../../sim/kernel")"
D="$D -DSIM_BOARD_CONFIG=\"$here/../../board/Core/Inc/FreeRTOSConfig.h\""
kernel="$S/sim_kernel.c $K/list.c $K/queue.c $K/timers.c $K/event_groups.c $K/CMSIS_RTOS_V2/cmsis_os2.c"
# -no-pie: cmsis_os2.c keeps the address of a mutex in 32 bits.
wrap="-no-pie -fno-pie -ffunction-sections -Wl,--gc-sections,--wrap=osDelay,--wrap=osDelayUntil,--wrap=xTaskPeriodicDelay,--wrap=xQueueReceive"
diag="$(ls "$root"/{../platform/health,shared/diag,drivers}/{chip_supply,task_wait,task_time,task_cpu,lock_wait,fpu_flags}.c "$root"/{../platform,shared}/log/*.c "$root"/../platform/lib/*.c 2>/dev/null || true)"  # older versions have them in shared/, drivers/ and logic/
[[ ! -f "$root/../platform/can/can.h" ]] || extra+=("$root/../platform/can/can_tx.c")
gcc -std=gnu11 -g -O2 -w $D -I"$S" -I"$K/include" -I"$K/CMSIS_RTOS_V2" -I"$here/include" -iquote "$here/include" -I"$root" -I"$root/.." -I"$only" -I"$root/board/Core/Inc" -I"$here/../include" -I"$root/board/FATFS/Target" -I"$root/board/FATFS/App" -I"$root/board/Middlewares/Third_Party/FatFs/src" \
  "$here/${3:-ecu_rig.c}" "${extra[@]}" "$root"/app/tasks/{error,rtd,canbus,bse,apps,bppc}_task.c "$root"/app/tasks/side_task_guard.c "$root"/app/logging/ecu_event_log.c "$root"/logic/{pedals,torque,faults}/*.c \
  "$root"/drivers/{canbus,cm200}.c $diag $kernel "$root"/drivers/ams_link/*.c "$root"/drivers/sensors/{poten,map,pressure_sensor}.c -lm $wrap -o "$out"
