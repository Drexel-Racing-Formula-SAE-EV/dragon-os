#!/usr/bin/env bash
# Author: Mahad Faisal* (2026)
# Build the bootloader of a board: build_bootloader.sh AMS|ECU <output directory>
# AMS: CAN and USB. ECU: USB.
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
B="$ROOT_DIR/platform/boot"; board="$1" OUT="$2"
case "$board" in AMS) id=1 ;; ECU) id=2 ;; *) echo "AMS or ECU" >&2; exit 2 ;; esac
arm-none-eabi-gcc -mcpu=cortex-m7 -mthumb -mfloat-abi=soft -std=gnu11 -Os -g3 \
  -ffunction-sections -fdata-sections -ffreestanding -Wall -Wextra -Werror -DSTM32F767xx -DBOOT_BOARD="$id" \
  "-ffile-prefix-map=$ROOT_DIR=." -I"$B" -I"$ROOT_DIR" \
  -isystem "$ROOT_DIR/$board/board/Drivers/CMSIS/Device/ST/STM32F7xx/Include" \
  -isystem "$ROOT_DIR/$board/board/Drivers/CMSIS/Include" \
  "$B/boot_main.c" "$B/boot_core.c" "$B/dfu_shared.c" "$B/dfu_link.c" "$ROOT_DIR/platform/lib/crc.c" \
  -nostartfiles -specs=nano.specs -specs=nosys.specs -T"$B/boot.ld" -Wl,--gc-sections \
  -Wl,-Map="$OUT/$board-bootloader.map" -o "$OUT/$board-bootloader.elf"
arm-none-eabi-size "$OUT/$board-bootloader.elf"
arm-none-eabi-objcopy -O binary "$OUT/$board-bootloader.elf" "$OUT/$board-bootloader.bin"
