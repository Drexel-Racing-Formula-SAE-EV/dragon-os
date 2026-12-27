# Tests of platform/ that run on a PC: make -C platform/host_tests
# A new test is unit/<name>_test.c plus one SRC_<name>_test line with the files it tests.
CC ?= cc
REPO := ../..
BUILD := build
CFLAGS += -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
	-I$(REPO) -Iinclude

TESTS := lib_test reg_check_test task_cpu_test task_cpu_short_test cli_core_test dfu_app_test board_values_test
SRC_lib_test := lib/crc.c
SRC_reg_check_test := log/reg_check.c
SRC_cli_core_test := cli/cli_core.c
SRC_dfu_app_test := boot/dfu_app.c boot/dfu_shared.c lib/crc.c
CFLAGS_dfu_app_test := -DECU_USB_BOOT=1 -Ifake
SRC_board_values_test := link/board_values.c link/values.c
CFLAGS_board_values_test := -DDER_BENCH_HOLDS=1
SRC_task_cpu_test := health/task_cpu.c
CFLAGS_task_cpu_test := -DTASK_CPU_HOST_TEST -DTASK_CPU_DETAIL=1
SRC_task_cpu_short_test := health/task_cpu.c
CFLAGS_task_cpu_short_test := -DTASK_CPU_HOST_TEST -DTASK_CPU_DETAIL=0

all ci: $(TESTS)

$(TESTS):
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CFLAGS_$@) unit/$@.c $(addprefix ../,$(SRC_$@)) -lm -o $(BUILD)/$@
	$(BUILD)/$@

clean:
	rm -rf $(BUILD)

.PHONY: all ci clean $(TESTS)
