#!/usr/bin/env bash
# Build the ECU USB bootloader into $1.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
B="$ROOT_DIR/platform/boot"; OUT="$1"
arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -mfloat-abi=soft -std=gnu11 -Os -g3 \
  -ffunction-sections -fdata-sections -ffreestanding -Wall -Wextra -Werror -DSTM32F767xx -DBOOT_BOARD=2 \
  "-ffile-prefix-map=$ROOT_DIR=." -I"$B" -I"$ROOT_DIR" \
  -isystem "$ROOT_DIR/ECU/board/Drivers/CMSIS/Device/ST/STM32F7xx/Include" \
  -isystem "$ROOT_DIR/ECU/board/Drivers/CMSIS/Include" \
  "$B/boot_main.c" "$B/boot_core.c" "$B/dfu_shared.c" "$B/dfu_link.c" "$ROOT_DIR/platform/lib/crc.c" \
  -nostartfiles -specs=nano.specs -specs=nosys.specs -T"$B/boot.ld" -Wl,--gc-sections \
  -Wl,-Map="$OUT/ECU-bootloader.map" -o "$OUT/ECU-bootloader.elf"
arm-none-eabi-size "$OUT/ECU-bootloader.elf"
arm-none-eabi-objcopy -O binary "$OUT/ECU-bootloader.elf" "$OUT/ECU-bootloader.bin"
