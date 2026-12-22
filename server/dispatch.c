/* Bang lenh: tach truong -> tim lenh -> kiem tra so truong
 * -> kiem tra dang nhap -> goi handler. */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "dispatch.h"
#include "account_cmd.h"
#include "game_cmd.h"
#include "net.h"
#include "room_cmd.h"
#include "session.h"

/* f[0] = ten lenh, f[1..nf-1] = tham so */
typedef void (*handler_fn)(int cid, char **f, int nf);

static void h_ping(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    net_sendf(cid, "OK|%s|%s", proto_cmd_info(CMD_PING)->name, R_PONG);
}

static const struct {
    CmdId      id;
    handler_fn fn;
} HANDLERS[CMD__COUNT] = {
    [CMD_PING]     = { CMD_PING,     h_ping },
    [CMD_REGISTER] = { CMD_REGISTER, cmd_register },
    [CMD_LOGIN]    = { CMD_LOGIN,    cmd_login },
    [CMD_LOGOUT]   = { CMD_LOGOUT,   cmd_logout },
    [CMD_CHPASS]   = { CMD_CHPASS,   cmd_chpass },
    [CMD_PROFILE]     = { CMD_PROFILE,     cmd_profile },
    [CMD_LEADERBOARD] = { CMD_LEADERBOARD, cmd_leaderboard },
    [CMD_ONLINE]      = { CMD_ONLINE,      cmd_online },
    [CMD_HISTORY]     = { CMD_HISTORY,     cmd_history },
    [CMD_ROOM_CREATE] = { CMD_ROOM_CREATE, cmd_room_create },
    [CMD_ROOM_LIST]   = { CMD_ROOM_LIST,   cmd_room_list },
    [CMD_ROOM_INFO]   = { CMD_ROOM_INFO,   cmd_room_info },
    [CMD_ROOM_LEAVE]  = { CMD_ROOM_LEAVE,  cmd_room_leave },
    [CMD_ROLESET]     = { CMD_ROLESET,     cmd_roleset },
    [CMD_JOIN_REQ]    = { CMD_JOIN_REQ,    cmd_join_req },
    [CMD_JOIN_CANCEL] = { CMD_JOIN_CANCEL, cmd_join_cancel },
    [CMD_JOIN_ACCEPT] = { CMD_JOIN_ACCEPT, cmd_join_accept },
    [CMD_JOIN_REJECT] = { CMD_JOIN_REJECT, cmd_join_reject },
    [CMD_INVITE]      = { CMD_INVITE,      cmd_invite },
    [CMD_INVITE_ACCEPT] = { CMD_INVITE_ACCEPT, cmd_invite_accept },
    [CMD_INVITE_REJECT] = { CMD_INVITE_REJECT, cmd_invite_reject },
    [CMD_KICK]        = { CMD_KICK,        cmd_kick },
    [CMD_START]       = { CMD_START,       cmd_start },
    [CMD_QUIT_GAME]   = { CMD_QUIT_GAME,   cmd_quit_game },
    [CMD_CHAT]        = { CMD_CHAT,        cmd_chat },
    [CMD_WOLF_VOTE]   = { CMD_WOLF_VOTE,   cmd_wolf_vote },
    [CMD_WOLFSEER]    = { CMD_WOLFSEER,    cmd_wolfseer },
    [CMD_SEE]         = { CMD_SEE,         cmd_see },
    [CMD_GUARD]       = { CMD_GUARD,       cmd_guard },
    [CMD_WITCH_SAVE]  = { CMD_WITCH_SAVE,  cmd_witch_save },
    [CMD_WITCH_POISON] = { CMD_WITCH_POISON, cmd_witch_poison },
    [CMD_WITCH_SKIP]  = { CMD_WITCH_SKIP,  cmd_witch_skip },
    [CMD_NOMINATE]    = { CMD_NOMINATE,    cmd_nominate },
    [CMD_NOMINATE_SKIP] = { CMD_NOMINATE_SKIP, cmd_nominate_skip },
    [CMD_FINAL]       = { CMD_FINAL,       cmd_final },
    [CMD_SHOOT]       = { CMD_SHOOT,       cmd_shoot },
};

void dispatch_line(int cid, char *line)
{
    char *f[PROTO_MAX_FIELDS];
    /* tim lenh theo ten (tam cat tai '|'); lenh co tail chi tach toi da 1 + max_args truong */
    char *bar = strchr(line, '|');
    if (bar) *bar = '\0';
    int id = proto_find_cmd(line);
    if (bar) *bar = '|';
    int maxf = PROTO_MAX_FIELDS;
    if (id >= 0 && proto_cmd_info((CmdId)id)->tail) maxf = 1 + proto_cmd_info((CmdId)id)->max_args;
    int nf = proto_split(line, f, maxf);
    if (id < 0) {
        net_sendf(cid, "ERR|%s|%s|Lenh khong ton tai", PROTO_NO_CMD, E_UNKNOWN_CMD);
        return;
    }
    const CmdInfo *ci = proto_cmd_info((CmdId)id);
    int nargs = nf - 1;
    if (nargs < ci->min_args || nargs > ci->max_args) {
        net_sendf(cid, "ERR|%s|%s|So truong khong hop le", ci->name, E_BAD_FIELDS);
        return;
    }
    if (ci->auth && session_user(cid) == NULL) {
        net_sendf(cid, "ERR|%s|%s|Can dang nhap truoc", ci->name, E_AUTH_REQUIRED);
        session_log(cid, "ACCESS_DENIED", "%s chua dang nhap", ci->name);
        return;
    }
    if (HANDLERS[id].fn == NULL) {   /* lenh da khai bao, chua co handler */
        net_sendf(cid, "ERR|%s|%s|Lenh khong ton tai", PROTO_NO_CMD, E_UNKNOWN_CMD);
        return;
    }
    HANDLERS[id].fn(cid, f, nf);
}

void dispatch_too_long(int cid)
{
    net_sendf(cid, "ERR|%s|%s|Dong vuot qua %d byte",
              PROTO_NO_CMD, E_LINE_TOO_LONG, MAX_LINE);
}
