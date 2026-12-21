/* REGISTER / LOGIN / LOGOUT / CHPASS (dac ta muc 3).
 * Khong bao gio ghi mat khau vao log; username chi ghi khi hop le. */
#include "account_cmd.h"

#include <time.h>

#include "../common/protocol.h"
#include "../common/util.h"
#include "account.h"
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
