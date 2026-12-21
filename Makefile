# Ma soi — build bang `make`, file chay nam trong bin/
CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -O2 -D_POSIX_C_SOURCE=200809L -MMD -MP
LDLIBS  =

BIN     = bin
OBJ     = $(BIN)/obj

COMMON_SRCS = common/protocol.c
SERVER_SRCS = server/main.c server/net.c server/dispatch.c $(COMMON_SRCS)

TEST_PROTOCOL_SRCS  = tests/test_protocol.c $(COMMON_SRCS)
TEST_NET_CLOSE_SRCS = tests/test_net_close.c server/net.c $(COMMON_SRCS)

TEST_BINS = $(BIN)/test_protocol $(BIN)/test_net_close

objs = $(patsubst %.c,$(OBJ)/%.o,$(1))

.PHONY: all server client test valgrind clean

# Task 5 se them bin/client vao day
all: $(BIN)/server $(TEST_BINS)

server: $(BIN)/server
client:

$(BIN)/server: $(call objs,$(SERVER_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_protocol: $(call objs,$(TEST_PROTOCOL_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_net_close: $(call objs,$(TEST_NET_CLOSE_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(OBJ)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

test: $(BIN)/server $(TEST_BINS)
	./$(BIN)/test_protocol
	./$(BIN)/test_net_close
	python3 tests/test_net.py $(BIN)/server

VG = valgrind --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all --error-exitcode=1 -q
valgrind: all bin/test_protocol bin/test_net_close
	$(VG) bin/test_protocol
	$(VG) bin/test_net_close
	WW_SERVER_WRAPPER="$(VG)" WW_TEST_SLOW=4 python3 tests/test_net.py bin/server

clean:
	rm -rf $(BIN)

-include $(shell find $(OBJ) -name '*.d' 2>/dev/null)
