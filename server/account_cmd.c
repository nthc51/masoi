/* REGISTER / LOGIN / LOGOUT / CHPASS (dac ta muc 3).
 * Khong bao gio ghi mat khau vao log; username chi ghi khi hop le. */
#include "account_cmd.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../common/protocol.h"
#include "../common/util.h"
#include "account.h"
#include "game_cmd.h"
#include "gamelog.h"
#include "net.h"
#include "session.h"

/* Ten an toan de dua vao log: ten hop le, nguoc lai "-" */
static const char *log_name(const char *u)
{
    return acc_valid_username(u) ? u : "-";
}

static void send_err(int cid, CmdId id, const char *code, const char *msg)
{
    net_sendf(cid, "ERR|%s|%s|%s", proto_cmd_info(id)->name, code, msg);
}

void cmd_register(int cid, char **f, int nf)
{
    (void)nf;
    const char *u = f[1], *p = f[2];
    const char *code = NULL, *msg = NULL;
    switch (acc_register(u, p, (long long)time(NULL))) {
    case ACC_OK:
        net_sendf(cid, "OK|%s|%s", proto_cmd_info(CMD_REGISTER)->name, u);
        session_log(cid, "REGISTER", "%s", u);
        return;
    case ACC_BAD_USERNAME:
        code = E_BAD_USERNAME;
        msg = "Ten dang nhap 3-20 ky tu [A-Za-z0-9_]";
        break;
    case ACC_BAD_PASSWORD:
        code = E_BAD_PASSWORD;
        msg = "Mat khau 6-64 ky tu, khong co '|' va dau cach";
        break;
    case ACC_EXISTS:
        code = E_USER_EXISTS;
        msg = "Ten dang nhap da ton tai";
        break;
    default:
        code = E_INTERNAL;
        msg = "Loi luu tai khoan";
        break;
    }
    send_err(cid, CMD_REGISTER, code, msg);
    session_log(cid, "REGISTER_FAIL", "%s %s", code, log_name(u));
}

void cmd_login(int cid, char **f, int nf)
{
    (void)nf;
    const char *u = f[1], *p = f[2];
    if (session_user(cid) != NULL) {
        send_err(cid, CMD_LOGIN, E_ALREADY_LOGGED_IN, "Da dang nhap, LOGOUT truoc");
        session_log(cid, "LOGIN_FAIL", "%s %s", E_ALREADY_LOGGED_IN, log_name(u));
        return;
    }
    int idx = -1;
    long long wait_ms = 0;
    AccResult r = acc_login(u, p, util_now_ms(), &idx, &wait_ms);
    if (r == ACC_LOCKED) {
        net_sendf(cid, "ERR|%s|%s|Tai khoan bi khoa, thu lai sau %lld giay",
                  proto_cmd_info(CMD_LOGIN)->name, E_LOCKED, (wait_ms + 999) / 1000);
        session_log(cid, "LOGIN_LOCKED", "%s", log_name(u));
        return;
    }
    const Account *a = r == ACC_OK ? acc_get(idx) : NULL;
    if (a == NULL) {
        send_err(cid, CMD_LOGIN, E_LOGIN_FAILED, "Sai ten dang nhap hoac mat khau");
        session_log(cid, "LOGIN_FAIL", "%s", log_name(u));
        return;
    }
    session_login(cid, a->name);   /* ten goc luc dang ky; kick phien cu neu co */
    net_sendf(cid, "OK|%s|%s", proto_cmd_info(CMD_LOGIN)->name, a->name);
    session_log(cid, "LOGIN", "%s", "");
    session_fire_login(cid);   /* sau OK|LOGIN: gui lai trang thai phong */
}

void cmd_logout(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    session_log(cid, "LOGOUT", "%s", "");
    session_logout(cid);
    net_sendf(cid, "OK|%s", proto_cmd_info(CMD_LOGOUT)->name);
}

void cmd_chpass(int cid, char **f, int nf)
{
    (void)nf;
    const char *me = session_user(cid);          /* dispatch da kiem tra auth */
    int idx = me ? acc_find(me) : -1;
    AccResult r = idx >= 0 ? acc_chpass(idx, f[1], f[2]) : ACC_IO;
    const char *code = NULL, *msg = NULL;
    switch (r) {
    case ACC_OK:
        net_sendf(cid, "OK|%s", proto_cmd_info(CMD_CHPASS)->name);
        session_log(cid, "CHPASS", "%s", "");
        return;
    case ACC_WRONG_OLD:
        code = E_WRONG_PASSWORD;
        msg = "Mat khau cu khong dung";
        break;
    case ACC_BAD_PASSWORD:
        code = E_BAD_PASSWORD;
        msg = "Mat khau 6-64 ky tu, khong co '|' va dau cach";
        break;
    default:
        code = E_INTERNAL;
        msg = "Loi luu tai khoan";
        break;
    }
    send_err(cid, CMD_CHPASS, code, msg);
    session_log(cid, "CHPASS_FAIL", "%s", code);
}

void cmd_profile(int cid, char **f, int nf)
{
    const char *who = nf > 1 ? f[1] : session_user(cid);   /* khong co u -> chinh minh */
    int idx = who ? acc_find(who) : -1;
    const Account *a = idx >= 0 ? acc_get(idx) : NULL;
    if (a == NULL) {
        send_err(cid, CMD_PROFILE, E_NO_SUCH_USER, "Khong co tai khoan nay");
        return;
    }
    net_sendf(cid, "OK|%s|%s|%d|%d|%d|%d", proto_cmd_info(CMD_PROFILE)->name,
              a->name, a->score, a->wins, a->losses, a->games);
}

void cmd_leaderboard(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    int top[LEADERBOARD_SIZE];
    int n = acc_top(top, LEADERBOARD_SIZE);
    char body[LEADERBOARD_SIZE * (USERNAME_MAX + 48) + 1];
    size_t len = 0;
    body[0] = '\0';
    for (int i = 0; i < n; i++) {
        const Account *a = acc_get(top[i]);
        if (a == NULL || len >= sizeof body) continue;
        int w = snprintf(body + len, sizeof body - len, "%s%s:%d:%d:%d",
                         len ? "," : "", a->name, a->score, a->wins, a->games);
        if (w > 0) len += (size_t)w;
    }
    net_sendf(cid, "OK|%s|%d|%s", proto_cmd_info(CMD_LEADERBOARD)->name, n, body);
}

/* HISTORY: cac van gan nhat cua chinh nguoi gui (ten lay tu phien). */
void cmd_history(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    if (cmd_rate_limited(cid, CMD_HISTORY)) return;   /* moi lan doc toi 256 KB */
    const char *me = session_user(cid);          /* dispatch da kiem tra auth */
    char body[HISTORY_SIZE * 96 + 1];
    int n = me ? gamelog_history(me, body, sizeof body) : 0;
    net_sendf(cid, "OK|%s|%d|%s", proto_cmd_info(CMD_HISTORY)->name, n, n > 0 ? body : "");
}

/* ONLINE: gom ten vao dong cho toi khi them ten nua se vuot MAX_LINE */
#define ONLINE_PREFIX_MAX 32   /* "OK|ONLINE|ddd/ddd|" co du cho */

void cmd_online(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    const char *names[MAX_CLIENTS];
    int n = session_online(names, MAX_CLIENTS);
    int start[MAX_CLIENTS + 1], lines = 0;     /* start[k] = ten dau cua dong k */
    size_t used = 0;
    for (int i = 0; i < n; i++) {
        size_t need = strlen(names[i]) + 1;    /* ten + dau ',' */
        if (i == 0 || used + need > (size_t)MAX_LINE - 1 - ONLINE_PREFIX_MAX) {
            start[lines++] = i;
            used = 0;
        }
        used += need;
    }
    start[lines] = n;
    for (int k = 0; k < lines; k++) {
        char row[MAX_LINE];
        size_t len = 0;
        row[0] = '\0';
        for (int i = start[k]; i < start[k + 1]; i++) {
            int w = snprintf(row + len, sizeof row - len, "%s%s", i > start[k] ? "," : "", names[i]);
            if (w > 0) len += (size_t)w;
        }
        net_sendf(cid, "OK|%s|%d/%d|%s", proto_cmd_info(CMD_ONLINE)->name, k + 1, lines, row);
    }
}
