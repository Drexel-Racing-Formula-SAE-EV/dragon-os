# Tests of platform/ that run on a PC: make -C platform/host_tests
# A new test is unit/<name>_test.c plus one SRC_<name>_test line with the files it tests.
CC ?= cc
REPO := ../..
BUILD := build
CFLAGS += -std=gnu11 -g -O1 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all \
	-I$(REPO) -Iinclude

TESTS := lib_test reg_check_test
SRC_lib_test := lib/crc.c
SRC_reg_check_test := log/reg_check.c

all ci: $(TESTS)

$(TESTS):
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(CFLAGS_$@) unit/$@.c $(addprefix ../,$(SRC_$@)) -lm -o $(BUILD)/$@
	$(BUILD)/$@

clean:
	rm -rf $(BUILD)

.PHONY: all ci clean $(TESTS)
