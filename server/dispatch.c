/* Bang lenh: tach truong -> tim lenh -> kiem tra so truong
 * -> kiem tra dang nhap -> goi handler. */
#include <stddef.h>
#include <string.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "dispatch.h"
#include "account_cmd.h"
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
    [CMD_ROOM_CREATE] = { CMD_ROOM_CREATE, cmd_room_create },
    [CMD_ROOM_LIST]   = { CMD_ROOM_LIST,   cmd_room_list },
    [CMD_ROOM_INFO]   = { CMD_ROOM_INFO,   cmd_room_info },
    [CMD_ROOM_LEAVE]  = { CMD_ROOM_LEAVE,  cmd_room_leave },
    [CMD_ROLESET]     = { CMD_ROLESET,     cmd_roleset },
};

/* Lenh co truong cuoi la van ban tu do: noi lai cac truong thua bang '|'
 * (de handler tu tu choi ten co '|' bang ma rieng thay vi BAD_FIELDS). */
static int rejoin_tail(char **f, int nf, int max_args)
{
    if (nf - 1 <= max_args) return nf;
    char *end = f[nf - 1] + strlen(f[nf - 1]);
    for (char *p = f[max_args]; p < end; p++)
        if (*p == '\0') *p = '|';
    return max_args + 1;
}

void dispatch_line(int cid, char *line)
{
    char *f[PROTO_MAX_FIELDS];
    int nf = proto_split(line, f, PROTO_MAX_FIELDS);
    int id = nf > 0 ? proto_find_cmd(f[0]) : -1;
    if (id == CMD_ROOM_CREATE) nf = rejoin_tail(f, nf, proto_cmd_info((CmdId)id)->max_args);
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
