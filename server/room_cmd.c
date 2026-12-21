/* Handler lenh phong (dac ta muc 5). user luon lay tu phien. */
#include "room_cmd.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../common/util.h"
#include "logger.h"
#include "net.h"
#include "room.h"
#include "session.h"

/* hook notify: gui toi phien dang giu user (neu con) */
static void on_notify(const char *user, const char *line)
{
    int cid = session_find(user);
    if (cid >= 0) net_send_line(cid, line);
}

/* phien dang ket thuc (da bi go khoi bang phien) van con peer de ghi log */
static int g_end_cid = -1;
static char g_end_user[USERNAME_MAX + 1];

static void on_log(const char *user, const char *action, const char *detail)
{
    int cid = session_find(user);
    if (cid < 0 && g_end_cid >= 0 && strcasecmp(user, g_end_user) == 0) cid = g_end_cid;
    log_event(cid >= 0 ? net_peer(cid) : NULL, user, action, "%s", detail);
}

/* phien ket thuc that (LOGOUT / mat ket noi): roi phong */
static void on_session_end(int cid, const char *user)
{
    g_end_cid = cid;
    snprintf(g_end_user, sizeof g_end_user, "%s", user);
    room_user_gone(user);
    g_end_cid = -1;
}

/* phien moi dang nhap xong: gui lai trang thai phong */
static void on_session_login(int cid, const char *user)
{
    (void)cid;
    room_resend(user);
}

void room_cmd_init(void)
{
    room_init(on_notify, on_log, util_scaled_ms(T_INVITE_EXPIRE));
    session_set_hooks(on_session_end, on_session_login);
}

static const char *cmd_name(CmdId id) { return proto_cmd_info(id)->name; }

static const char *err_text(RoomErr e)
{
    switch (e) {
    case RM_NOT_IN_ROOM:     return "Ban chua o phong nao";
    case RM_ALREADY_IN_ROOM: return "Ban dang o trong mot phong";
    case RM_NO_SUCH_ROOM:    return "Khong co phong nay";
    case RM_FULL:            return "Phong da day";
    case RM_PLAYING:         return "Phong dang choi";
    case RM_NOT_OWNER:       return "Chi chu phong moi lam duoc";
    case RM_BAD_NAME:        return "Ten phong 1-32 byte, khong co '|' hay ky tu dieu khien";
    case RM_BAD_ROLE:        return "Vai khong hop le";
    default:                 return "Loi phong";
    }
}

static void send_room_err(int cid, CmdId id, RoomErr e)
{
    net_sendf(cid, "ERR|%s|%s|%s", cmd_name(id), room_err_code(e), err_text(e));
}

void cmd_room_create(int cid, char **f, int nf)
{
    (void)nf;
    int id = 0;
    RoomErr e = room_create(session_user(cid), f[1], &id);
    if (e != RM_OK) {
        send_room_err(cid, CMD_ROOM_CREATE, e);
        return;
    }
    const Room *r = room_get(id);
    net_sendf(cid, "OK|%s|%d|%s", cmd_name(CMD_ROOM_CREATE), id, r ? r->name : "");
}

void cmd_room_list(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    int ids[MAX_CLIENTS];
    int n = room_list(ids, MAX_CLIENTS);
    if (n == 0) {
        net_sendf(cid, "OK|%s|0/0", cmd_name(CMD_ROOM_LIST));
        return;
    }
    for (int i = 0; i < n; i++) {
        const Room *r = room_get(ids[i]);
        if (r == NULL) continue;
        net_sendf(cid, "OK|%s|%d/%d|%d|%s|%s|%d/%d|%s", cmd_name(CMD_ROOM_LIST), i + 1, n,
                  r->id, r->name, r->members[0], r->n, MAX_PLAYERS,
                  r->state == ROOM_WAITING ? "WAITING" : "PLAYING");
    }
}

void cmd_room_info(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    char line[MAX_LINE];
    int id = room_of(session_user(cid));
    if (id == 0) {
        send_room_err(cid, CMD_ROOM_INFO, RM_NOT_IN_ROOM);
        return;
    }
    if (room_info_line(id, "OK", line, sizeof line) < 0) {
        send_room_err(cid, CMD_ROOM_INFO, RM_INTERNAL);
        return;
    }
    net_send_line(cid, line);
}

void cmd_room_leave(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    RoomErr e = room_leave(session_user(cid));
    if (e != RM_OK) {
        send_room_err(cid, CMD_ROOM_LEAVE, e);
        return;
    }
    net_sendf(cid, "OK|%s", cmd_name(CMD_ROOM_LEAVE));
}

void cmd_roleset(int cid, char **f, int nf)
{
    (void)nf;
    int on;
    if (strcasecmp(f[2], VAL_ON) == 0) on = 1;
    else if (strcasecmp(f[2], VAL_OFF) == 0) on = 0;
    else {
        net_sendf(cid, "ERR|%s|%s|Gia tri phai la on hoac off", cmd_name(CMD_ROLESET), E_BAD_VALUE);
        return;
    }
    RoomErr e = room_set_role(session_user(cid), f[1], on);
    if (e != RM_OK) {
        send_room_err(cid, CMD_ROLESET, e);
        return;
    }
    int ro = proto_find_role(f[1]);   /* room_set_role da xac nhan vai hop le */
    net_sendf(cid, "OK|%s|%s|%s", cmd_name(CMD_ROLESET), proto_role_name((SpecialRole)ro),
              on ? VAL_ON : VAL_OFF);
}

long long room_cmd_poll_timeout(long long now)
{
    long long d = room_next_deadline();
    if (d < 0) return -1;
    long long left = d - now;
    if (left < 0) left = 0;
    return left > INT_MAX ? INT_MAX : left;
}
