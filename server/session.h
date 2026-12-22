/* Bang phien theo cid: noi DUY NHAT tra loi "ket noi nay la ai".
 * Moi tai khoan chi 1 phien; dang nhap noi khac thi kick phien cu. */
#ifndef WW_SESSION_H
#define WW_SESSION_H

void        session_init(void);
void        session_on_open(int cid);     /* net hook: log CONNECT */
void        session_on_close(int cid);    /* net hook: log DISCONNECT, xoa phien */
const char *session_user(int cid);        /* NULL neu chua dang nhap */
int         session_find(const char *user);   /* cid dang giu user (khong phan biet hoa thuong); -1 */
/* Gan user cho cid. Neu user dang o cid khac: gui EVT|KICKED|... cho cid do,
 * xoa phien cua no, net_close no, log KICK_OLD_SESSION. Tra cid bi kick hoac -1. */
int         session_login(int cid, const char *user);
void        session_logout(int cid);
typedef void (*session_user_fn)(int cid, const char *user);
typedef void (*session_end_fn)(int cid, const char *user, int lost);
/* on_end: phien ket thuc; lost = 1: mat ket noi, 0: LOGOUT. KHONG goi cho phien cu
 * bi phien moi tiep quan (session_login). on_login: sau khi dang nhap thanh cong
 * (do cmd_login goi sau khi da gui OK|LOGIN). Hook NULL thi bo qua. */
void        session_set_hooks(session_end_fn on_end, session_user_fn on_login);
void        session_fire_login(int cid);   /* goi on_login cho phien cua cid */
/* Ten cac user dang dang nhap, sap tang (khong phan biet hoa thuong). Tra so ten. */
int         session_online(const char **names, int max);
/* Xo token chung cho CHAT/WOLF_VOTE/HISTORY (RATE_BURST, hoi RATE_PER_SEC/giay
 * that). Tru 1 token neu con -> 1; het -> 0. Xo di theo tai khoan: tiep quan,
 * ket noi lai hay LOGOUT roi LOGIN deu nhan lai xo cu, khong duoc day lai. */
int         session_rate_ok(int cid, long long now_ms);
/* 1 neu lan bi tu choi vua roi la lan dau sau 1 lan duoc (chi log lan do). */
int         session_rate_first_refusal(int cid);
/* log_event voi peer = net_peer(cid), user = session_user(cid) */
void        session_log(int cid, const char *action, const char *fmt, ...)
            __attribute__((format(printf, 3, 4)));

#endif
