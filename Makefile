CC      ?= cc
CFLAGS  ?= -O3 -std=c11 -Wall -Wextra -Werror
INC     := -Iinclude

BUILD_DIR := build
CLI_BIN   := $(BUILD_DIR)/noi
TEST_BIN  := $(BUILD_DIR)/test_noi
TEST_SAN  := $(BUILD_DIR)/test_noi_san

.PHONY: all cli test test-cli test-san clean

all: cli

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

cli: $(CLI_BIN)

$(CLI_BIN): src/noi_cli.c include/noi.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(INC) src/noi_cli.c -o $@

$(TEST_BIN): tests/test_noi.c include/noi.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(INC) tests/test_noi.c -o $@

$(TEST_SAN): tests/test_noi.c include/noi.h | $(BUILD_DIR)
	$(CC) -O1 -g -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer $(INC) tests/test_noi.c -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

test-cli: cli
	bash tests/cli_test.sh

test-san: $(TEST_SAN)
	./$(TEST_SAN)

clean:
	rm -rf $(BUILD_DIR)
