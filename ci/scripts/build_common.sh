# Author: Mahad Faisal* (2026)
# What the firmware builds of both boards have in common. Not run by itself:
# ci/ams/build_ams_headless_gcc.sh and ci/ecu/build_ecu_headless_gcc.sh read it in.
#
# The board sets ROOT_DIR, FW_DIR (its folder), BUILD_DIR, linker_script and its own
# flags, and adds to CFLAGS, INCLUDES, SOURCES and LDFLAGS. What a build may contain and
# which flags it needs is decided there, not here.

[[ -n "${ROOT_DIR:-}" && -n "${FW_DIR:-}" ]] || { echo "Set ROOT_DIR and FW_DIR first" >&2; exit 2; }
RTOS_DIR="$ROOT_DIR/third_party/FreeRTOS"
RTOS_PORT=GCC/ARM_CM7/r0p1

CPU_FLAGS=(-mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard)

COMMON_CFLAGS=(
  "${CPU_FLAGS[@]}"
  -std=gnu11
  -ffunction-sections
  -fdata-sections
  -Wall
  -Wextra
  -Wno-unused-parameter
  -Wno-missing-field-initializers
  -DUSE_HAL_DRIVER
  -DSTM32F767xx
)

COMMON_INCLUDES=(
  -I"$FW_DIR"
  -I"$ROOT_DIR"
  -I"$FW_DIR/board/Core/Inc"
  -I"$FW_DIR/board/Drivers/STM32F7xx_HAL_Driver/Inc"
  -I"$FW_DIR/board/Drivers/STM32F7xx_HAL_Driver/Inc/Legacy"
  -I"$FW_DIR/board/Drivers/CMSIS/Device/ST/STM32F7xx/Include"
  -I"$FW_DIR/board/Drivers/CMSIS/Include"
  -I"$FW_DIR/board/Middlewares/Third_Party/CmBacktrace"
)

COMMON_LDFLAGS=(
  "${CPU_FLAGS[@]}"
  -Wl,--gc-sections
  -specs=nano.specs
  -specs=nosys.specs
  -lc
  -lm
  -lnosys
)

SOURCES=()

# add_sources <arguments of find>: every .c file there, in a fixed order, because the
# order decides where the linker puts things.
add_sources() {
  local src
  while IFS= read -r src; do SOURCES+=("$src"); done < <(find "$@" -name "*.c" -print | sort)
}

# The kernel, and its include folders. Set RTOS_PORT before for another port. heap_4.c
# only comes in when the board's FreeRTOSConfig.h allows dynamic memory.
add_freertos() {
  local config="$FW_DIR/board/Core/Inc/FreeRTOSConfig.h" src
  local files=(croutine event_groups list queue stream_buffer tasks timers CMSIS_RTOS_V2/cmsis_os2 "portable/$RTOS_PORT/port")
  case "$(sed -nE 's/^[[:space:]]*#define[[:space:]]+configSUPPORT_DYNAMIC_ALLOCATION[[:space:]]+([01])([[:space:]].*)?$/\1/p' "$config")" in
    1) files+=(portable/MemMang/heap_4) ;;
    0) echo "FreeRTOS static-only build: heap_4.c excluded." ;;
    *) echo "Unable to resolve configSUPPORT_DYNAMIC_ALLOCATION in $config" >&2; exit 1 ;;
  esac
  for src in "${files[@]}"; do
    [[ -f "$RTOS_DIR/$src.c" ]] || { echo "Missing expected FreeRTOS source: $RTOS_DIR/$src.c" >&2; exit 1; }
    SOURCES+=("$RTOS_DIR/$src.c")
  done
  INCLUDES+=(-I"$RTOS_DIR/include" -I"$RTOS_DIR/CMSIS_RTOS_V2" -I"$RTOS_DIR/portable/$RTOS_PORT")
}

# Compile SOURCES and the start-up code into OBJECTS, one file per processor at a time.
# The board may have a function file_flags <source> <index in SOURCES> that sets
# FILE_FLAGS, the flags for that one file.
compile_all() {
  local i src rel obj failed="$BUILD_DIR/.compile_failed" at_once; at_once="$(nproc)"
  OBJECTS=()
  echo "Compiling ${#SOURCES[@]} C files..."
  for i in "${!SOURCES[@]}"; do
    src="${SOURCES[$i]}"
    rel="${src#"$FW_DIR"/}"; rel="${rel#"$ROOT_DIR"/}"; obj="$BUILD_DIR/${rel//\//_}.o"
    FILE_FLAGS=(); ! declare -F file_flags >/dev/null || file_flags "$src" "$i"
    while (( $(jobs -rp | wc -l) >= at_once )); do wait -n || true; done
    [[ ! -e "$failed" ]] || break
    { arm-none-eabi-gcc "${CFLAGS[@]}" "${FILE_FLAGS[@]}" "${INCLUDES[@]}" -c "$src" -o "$obj" || touch "$failed"; } &
    OBJECTS+=("$obj")
  done
  wait
  [[ ! -e "$failed" ]] || { rm -f "$failed"; echo "Compilation failed." >&2; exit 1; }

  obj="$BUILD_DIR/startup_stm32f767zitx.o"
  arm-none-eabi-gcc "${CFLAGS[@]}" "${INCLUDES[@]}" -x assembler-with-cpp \
    -c "$FW_DIR/board/Core/Startup/startup_stm32f767zitx.s" -o "$obj"
  OBJECTS+=("$obj")
}

# link_elf <name>: OBJECTS to <name>.elf and <name>.map
link_elf() {
  echo "Linking $1.elf..."
  arm-none-eabi-gcc "${OBJECTS[@]}" -T"$linker_script" -Wl,-Map="$BUILD_DIR/$1.map" "${LDFLAGS[@]}" -o "$BUILD_DIR/$1.elf"
  arm-none-eabi-size "$BUILD_DIR/$1.elf"
}

make_bin() {
  arm-none-eabi-objcopy -O binary --gap-fill 0xFF -R .dfu_header "$BUILD_DIR/$1.elf" "$BUILD_DIR/$1.bin"
}

make_hex_and_list() {
  arm-none-eabi-objcopy -O ihex "$BUILD_DIR/$1.elf" "$BUILD_DIR/$1.hex"
  arm-none-eabi-objdump -h -S "$BUILD_DIR/$1.elf" > "$BUILD_DIR/$1.list"
}

# pack_image <board> <cells> <profile> <text after the commit> <more for dfu_pack.py>:
# the bootloader, and the image that Tools/flash/derflash.py sends.
pack_image() {
  local board="$1" name="DER26-${1^^}"
  bash "$ROOT_DIR/ci/scripts/build_bootloader.sh" "${board^^}" "$BUILD_DIR"
  python3 "$ROOT_DIR/Tools/flash/dfu_pack.py" --board "$board" --app "$BUILD_DIR/$name.bin" --elf "$BUILD_DIR/$name.elf" \
    --boot "$BUILD_DIR/${board^^}-bootloader.bin" --out "$BUILD_DIR" --cells "$2" --profile "$3" \
    --version "$(git -C "$ROOT_DIR" rev-parse --short=10 HEAD 2>/dev/null || echo nogit) $4"
}
