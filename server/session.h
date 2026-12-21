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
/* Ten cac user dang dang nhap, sap tang (khong phan biet hoa thuong). Tra so ten. */
int         session_online(const char **names, int max);
/* log_event voi peer = net_peer(cid), user = session_user(cid) */
void        session_log(int cid, const char *action, const char *fmt, ...)
            __attribute__((format(printf, 3, 4)));

#endif
