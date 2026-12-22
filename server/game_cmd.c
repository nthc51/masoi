/* Handler lenh trong van: START, QUIT_GAME. user luon lay tu phien. */
#include "game_cmd.h"

#include <stdint.h>
#include <stdio.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../common/util.h"
#include "game_flow.h"
#include "net.h"
#include "room.h"
#include "session.h"

static const char *cmd_name(CmdId id) { return proto_cmd_info(id)->name; }

static const char *owner_err_text(RoomErr e)
{
    switch (e) {
    case RM_NOT_IN_ROOM: return "Ban chua o phong nao";
    case RM_NOT_OWNER:   return "Chi chu phong moi lam duoc";
    case RM_PLAYING:     return "Phong dang choi";
    default:             return "Loi phong";
    }
}

static void send_err(int cid, CmdId id, const char *code, const char *msg)
{
    net_sendf(cid, "ERR|%s|%s|%s", cmd_name(id), code, msg);
}

/* Kiem tra: chu phong WAITING -> du nguoi -> moi thanh vien dang co phien. */
void cmd_start(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    const char *me = session_user(cid);
    RoomErr e = room_owner_check(me, cmd_name(CMD_START));
    if (e != RM_OK) {
        send_err(cid, CMD_START, room_err_code(e), owner_err_text(e));
        return;
    }
    int rid = room_of(me);
    const Room *r = room_get(rid);
    if (r == NULL || r->n < MIN_PLAYERS) {
        send_err(cid, CMD_START, E_NOT_ENOUGH_PLAYERS, "Can tu 5 den 12 nguoi");
        return;
    }
    for (int i = 0; i < r->n; i++)
        if (session_find(r->members[i]) < 0) {
            send_err(cid, CMD_START, E_PLAYER_OFFLINE, "Co nguoi dang mat ket noi");
            return;
        }
    uint64_t seed = 0;
    if (util_random_bytes(&seed, sizeof seed) != 0 || flow_start(rid, seed) != 0) {
        send_err(cid, CMD_START, E_INTERNAL, "Khong bat dau duoc van");
        return;
    }
    net_sendf(cid, "OK|%s", cmd_name(CMD_START));
}

void cmd_quit_game(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    const char *me = session_user(cid);
    int rid = 0;
    if (flow_game_of(me, &rid) == NULL) {
        send_err(cid, CMD_QUIT_GAME, E_NOT_IN_GAME, "Ban khong o van nao");
        session_log(cid, "ACCESS_DENIED", "%s khong o van nao", cmd_name(CMD_QUIT_GAME));
        return;
    }
    session_log(cid, "QUIT_GAME", "room=%d", rid);
    flow_quit(me);
    room_leave(me);
    net_sendf(cid, "OK|%s", cmd_name(CMD_QUIT_GAME));
}
