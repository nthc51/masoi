# Ma soi — build bang `make`, file chay nam trong bin/
CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -O2 -D_POSIX_C_SOURCE=200809L -MMD -MP
LDLIBS  =

BIN     = bin
OBJ     = $(BIN)/obj

COMMON_SRCS = common/protocol.c

TEST_PROTOCOL_SRCS = tests/test_protocol.c $(COMMON_SRCS)

objs = $(patsubst %.c,$(OBJ)/%.o,$(1))

.PHONY: all server client test clean

# Task 3/5 se them bin/server, bin/client vao day
all: $(BIN)/test_protocol

server:
client:

$(BIN)/test_protocol: $(call objs,$(TEST_PROTOCOL_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(OBJ)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

test: $(BIN)/test_protocol
	./$(BIN)/test_protocol

clean:
	rm -rf $(BIN)

-include $(shell find $(OBJ) -name '*.d' 2>/dev/null)
