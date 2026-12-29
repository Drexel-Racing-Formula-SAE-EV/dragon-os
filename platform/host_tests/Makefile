# Author: Mahad Faisal (2026)
# Tests of platform/ that run on a PC: make -C platform/host_tests
# A new test is unit/<name>_test.c plus one SRC_<name>_test line with the files it tests.
CC ?= cc
REPO := ../..
BUILD := build
CFLAGS += -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
	-I$(REPO) -Iinclude

TESTS := lib_test reg_check_test task_cpu_test task_cpu_short_test cli_core_test dfu_app_test board_values_test \
	hold_timer_test watchdog_test event_store_test task_stack_test adc_test pwm_test pulse_in_test pulse_in_race_test sensor_test can_test \
	sim_kernel_test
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
CFLAGS_task_stack_test := -Iunit/rtos_log_include
CFLAGS_watchdog_test := -Ifake -Iunit/rtos_log_include
SRC_event_store_test := log/event_store.c lib/crc.c
SRC_adc_test := hw/adc.c
SRC_pwm_test := hw/pwm.c
SRC_pulse_in_test := hw/pulse_in.c
SRC_pulse_in_race_test := hw/pulse_in.c
SRC_sensor_test := sensor/sensor.c hw/adc.c
SRC_can_test := can/can_tx.c host_tests/can/can_pc.c host_tests/can/can_scenarios.c

# The real kernel on simulated time. It has several stacks, which the memory checker doesn't know.
KERNEL := ../third_party/FreeRTOS
SRC_sim_kernel_test := ../sim/kernel/sim_kernel.c $(KERNEL)/list.c $(KERNEL)/queue.c
CFLAGS_sim_kernel_test := -fno-sanitize=address -Wno-unused-parameter -I$(REPO)/sim/kernel \
	-Iunit/sim_kernel_config -I$(REPO)/third_party/FreeRTOS/include

all ci: $(TESTS)

$(TESTS):
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CFLAGS_$@) unit/$@.c $(addprefix ../,$(SRC_$@)) -lm -o $(BUILD)/$@
	$(BUILD)/$@

clean:
	rm -rf $(BUILD)

.PHONY: all ci clean $(TESTS)
