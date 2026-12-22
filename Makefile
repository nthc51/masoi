# Ma soi — build bang `make`, file chay nam trong bin/
CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -O2 -D_POSIX_C_SOURCE=200809L -MMD -MP
LDLIBS  =

BIN     = bin
OBJ     = $(BIN)/obj

COMMON_SRCS = common/protocol.c common/util.c
SERVER_SRCS = server/main.c server/net.c server/dispatch.c server/logger.c \
              server/account.c server/session.c server/account_cmd.c \
              server/room.c server/room_cmd.c server/timer.c \
              server/game.c server/game_flow.c server/game_cmd.c \
              server/gamelog.c server/flow_log.c $(COMMON_SRCS)
CLIENT_SRCS = client/main.c client/commands.c client/ui.c client/online.c \
              client/game_view.c client/filerecv.c client/history.c $(COMMON_SRCS)

TEST_PROTOCOL_SRCS  = tests/test_protocol.c client/commands.c client/online.c client/game_view.c client/ui.c client/history.c $(COMMON_SRCS)
TEST_NET_CLOSE_SRCS = tests/test_net_close.c server/net.c server/logger.c $(COMMON_SRCS)

TEST_ACCOUNT_SRCS   = tests/test_account.c server/account.c common/util.c
LDLIBS_CRYPT = -lcrypt

TEST_ROOM_SRCS      = tests/test_room.c server/room.c common/protocol.c
TEST_GAME_SRCS      = tests/test_game.c server/game.c common/protocol.c
TEST_TIMER_SRCS     = tests/test_timer.c server/timer.c
TEST_GAMELOG_SRCS   = tests/test_gamelog.c server/gamelog.c

TEST_FILERECV_SRCS  = tests/test_filerecv.c client/filerecv.c common/protocol.c

TEST_TAKEOVER_SRCS = tests/test_session_takeover.c server/net.c server/session.c server/logger.c $(COMMON_SRCS)

TEST_BINS = $(BIN)/test_protocol $(BIN)/test_net_close $(BIN)/test_account $(BIN)/test_room \
            $(BIN)/test_game $(BIN)/test_session_takeover $(BIN)/test_timer \
            $(BIN)/test_gamelog $(BIN)/test_filerecv

objs = $(patsubst %.c,$(OBJ)/%.o,$(1))

.PHONY: all server client test valgrind clean

all: $(BIN)/server $(BIN)/client $(TEST_BINS)

server: $(BIN)/server
client: $(BIN)/client

$(BIN)/server: $(call objs,$(SERVER_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS) $(LDLIBS_CRYPT)

$(BIN)/client: $(call objs,$(CLIENT_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_protocol: $(call objs,$(TEST_PROTOCOL_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_net_close: $(call objs,$(TEST_NET_CLOSE_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_account: $(call objs,$(TEST_ACCOUNT_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS) $(LDLIBS_CRYPT)

$(BIN)/test_session_takeover: $(call objs,$(TEST_TAKEOVER_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_room: $(call objs,$(TEST_ROOM_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_game: $(call objs,$(TEST_GAME_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_timer: $(call objs,$(TEST_TIMER_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_gamelog: $(call objs,$(TEST_GAMELOG_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(BIN)/test_filerecv: $(call objs,$(TEST_FILERECV_SRCS))
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

$(OBJ)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

test: all
	./$(BIN)/test_protocol
	./$(BIN)/test_net_close
	./$(BIN)/test_account
	./$(BIN)/test_room
	./$(BIN)/test_game
	./$(BIN)/test_session_takeover
	./$(BIN)/test_timer
	./$(BIN)/test_gamelog
	./$(BIN)/test_filerecv
	python3 tests/test_net.py $(BIN)/server
	python3 tests/test_session.py $(BIN)/server
	python3 tests/test_room.py $(BIN)/server
	python3 tests/test_game_flow.py $(BIN)/server
	python3 tests/test_gamelog.py $(BIN)/server
	python3 tests/test_resync.py $(BIN)/server

VG = valgrind --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all --error-exitcode=1 -q
# client: ma 1 la ket qua hop le (mat ket noi) nen valgrind bao loi bang 99
VGC = valgrind --leak-check=full --show-leak-kinds=all --errors-for-leak-kinds=all --error-exitcode=99 -q
valgrind: all
	$(VG) bin/test_protocol
	$(VG) bin/test_net_close
	$(VG) bin/test_account
	$(VG) bin/test_room
	$(VG) bin/test_game
	$(VG) bin/test_session_takeover
	$(VG) bin/test_timer
	$(VG) bin/test_gamelog
	$(VG) bin/test_filerecv
	WW_SERVER_WRAPPER="$(VG)" WW_CLIENT_WRAPPER="$(VGC)" WW_TEST_SLOW=4 python3 tests/test_net.py bin/server
	WW_SERVER_WRAPPER="$(VG)" WW_TEST_SLOW=4 python3 tests/test_session.py bin/server
	WW_SERVER_WRAPPER="$(VG)" WW_TEST_SLOW=4 python3 tests/test_room.py bin/server
	WW_SERVER_WRAPPER="$(VG)" WW_TEST_SLOW=4 python3 tests/test_game_flow.py bin/server
	WW_SERVER_WRAPPER="$(VG)" WW_CLIENT_WRAPPER="$(VGC)" WW_TEST_SLOW=4 python3 tests/test_gamelog.py bin/server
	WW_SERVER_WRAPPER="$(VG)" WW_CLIENT_WRAPPER="$(VGC)" WW_TEST_SLOW=4 python3 tests/test_resync.py bin/server

clean:
	rm -rf $(BIN)

-include $(shell find $(OBJ) -name '*.d' 2>/dev/null)
