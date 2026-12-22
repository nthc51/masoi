/* Handler lenh phong (dac ta muc 5). user luon lay tu phien. */
#include "room_cmd.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../common/util.h"
#include "game_flow.h"
#include "logger.h"
#include "net.h"
#include "room.h"
#include "session.h"
#include "timer.h"

static int g_room_timer;   /* hen gio het han yeu cau/loi moi; 0 = khong co */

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

/* Phien ket thuc that. Mat ket noi giua van: giu cho, van la thanh vien phong.
 * LOGOUT, hoac khong o van: roi phong. */
static void on_session_end(int cid, const char *user, int lost)
{
    int rid = 0;
    if (lost && flow_game_of(user, &rid)) {
        log_event(net_peer(cid), user, "PLAYER_DC", "room=%d", rid);
        if (flow_hold(user)) return;
    }
    g_end_cid = cid;
    snprintf(g_end_user, sizeof g_end_user, "%s", user);
    if (flow_game_of(user, &rid)) {   /* dang trong van: roi van truoc (quyet dinh 2) */
        log_event(net_peer(cid), user, "QUIT_GAME", "room=%d via=SESSION_END", rid);
        flow_quit(user);
    }
    room_user_gone(user);
    g_end_cid = -1;
}

/* phien moi dang nhap xong: gui lai trang thai phong va van, het giu cho */
static void on_session_login(int cid, const char *user)
{
    (void)cid;
    room_resend(user);
    flow_resync(user);
    flow_back(user);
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
    case RM_REQ_PENDING:     return "Ban dang co yeu cau xin vao dang cho";
    case RM_NO_REQUEST:      return "Khong co yeu cau xin vao nay";
    case RM_NO_INVITE:       return "Khong co loi moi nay";
    case RM_ALREADY_INVITED: return "Da moi nguoi nay roi";
    case RM_TARGET_IN_ROOM:  return "Nguoi nay dang o phong khac";
    case RM_NOT_MEMBER:      return "Nguoi nay khong o trong phong";
    case RM_BAD_TARGET:      return "Doi tuong khong hop le";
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
    int rid = 0;
    if (flow_game_of(session_user(cid), &rid)) {   /* phong dang choi: roi van truoc */
        session_log(cid, "QUIT_GAME", "room=%d via=ROOM_LEAVE", rid);
        flow_quit(session_user(cid));
    }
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
    RoomErr oe = room_owner_check(session_user(cid), cmd_name(CMD_ROLESET));
    if (oe != RM_OK) {   /* chu phong truoc, roi moi xet gia tri */
        send_room_err(cid, CMD_ROLESET, oe);
        return;
    }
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

/* id phong: toan truong la so nguyen thap phan 1..INT_MAX; khong hop le -> 0 */
static int parse_room_id(const char *s)
{
    if (s[0] < '0' || s[0] > '9') return 0;   /* chan dau, khoang trang */
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (*end != '\0' || v < 1 || v > INT_MAX) return 0;
    return (int)v;
}

void cmd_join_req(int cid, char **f, int nf)
{
    (void)nf;
    int id = parse_room_id(f[1]);
    RoomErr e = id == 0 ? RM_NO_SUCH_ROOM : room_join_req(session_user(cid), id, util_now_ms());
    if (e != RM_OK) {
        send_room_err(cid, CMD_JOIN_REQ, e);
        return;
    }
    net_sendf(cid, "OK|%s|%d", cmd_name(CMD_JOIN_REQ), id);
}

void cmd_join_cancel(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    RoomErr e = room_join_cancel(session_user(cid));
    if (e != RM_OK) {
        send_room_err(cid, CMD_JOIN_CANCEL, e);
        return;
    }
    net_sendf(cid, "OK|%s", cmd_name(CMD_JOIN_CANCEL));
}

/* lenh chu phong len mot ten user; ten tra ve la ten goc cua tai khoan (neu dang online) */
static void owner_target_cmd(int cid, CmdId cmd, const char *typed, int need_online,
                             RoomErr (*fn)(const char *owner, const char *target))
{
    char name[USERNAME_MAX + 1];
    if (need_online) {   /* kiem tra chu phong truoc khi xet nguoi nhan */
        RoomErr oe = room_owner_check(session_user(cid), cmd_name(cmd));
        if (oe != RM_OK) {
            send_room_err(cid, cmd, oe);
            return;
        }
    }
    int tcid = session_find(typed);
    if (tcid < 0 && need_online) {
        net_sendf(cid, "ERR|%s|%s|Nguoi nay khong online", cmd_name(cmd), E_USER_OFFLINE);
        return;
    }
    snprintf(name, sizeof name, "%s", tcid >= 0 ? session_user(tcid) : typed);
    RoomErr e = fn(session_user(cid), name);
    if (e != RM_OK) {
        send_room_err(cid, cmd, e);
        return;
    }
    net_sendf(cid, "OK|%s|%s", cmd_name(cmd), name);
}

static RoomErr invite_now(const char *owner, const char *target)
{
    return room_invite(owner, target, util_now_ms());
}

void cmd_join_accept(int cid, char **f, int nf)
{
    (void)nf;
    owner_target_cmd(cid, CMD_JOIN_ACCEPT, f[1], 0, room_join_accept);
}

void cmd_join_reject(int cid, char **f, int nf)
{
    (void)nf;
    owner_target_cmd(cid, CMD_JOIN_REJECT, f[1], 0, room_join_reject);
}

void cmd_invite(int cid, char **f, int nf)
{
    (void)nf;
    owner_target_cmd(cid, CMD_INVITE, f[1], 1, invite_now);
}

void cmd_kick(int cid, char **f, int nf)
{
    (void)nf;
    owner_target_cmd(cid, CMD_KICK, f[1], 0, room_kick);
}

/* tra loi/tu choi loi moi theo id phong; id sai -> NO_INVITE */
static void invite_id_cmd(int cid, CmdId cmd, const char *typed,
                          RoomErr (*fn)(const char *user, int id))
{
    int id = parse_room_id(typed);
    RoomErr e = id == 0 ? RM_NO_INVITE : fn(session_user(cid), id);
    if (e != RM_OK) {
        send_room_err(cid, cmd, e);
        return;
    }
    net_sendf(cid, "OK|%s|%d", cmd_name(cmd), id);
}

void cmd_invite_accept(int cid, char **f, int nf)
{
    (void)nf;
    invite_id_cmd(cid, CMD_INVITE_ACCEPT, f[1], room_invite_accept);
}

void cmd_invite_reject(int cid, char **f, int nf)
{
    (void)nf;
    invite_id_cmd(cid, CMD_INVITE_REJECT, f[1], room_invite_reject);
}

static void on_room_timer(void *arg, long long now)
{
    (void)arg;
    g_room_timer = 0;
    room_expire(now);
}

void room_cmd_rearm(void)
{
    timer_cancel(g_room_timer);
    long long d = room_next_deadline();
    g_room_timer = d < 0 ? 0 : timer_add(d, on_room_timer, NULL);
}
