/* Quan ly ket noi: 1 luong, poll(), socket non-blocking.
 * Moi ket noi co bo dem vao (LineBuf) va hang doi ra rieng.
 * net_close chi danh dau; fd duoc close() o cuoi vong poll. */
#ifndef WW_NET_H
#define WW_NET_H

#include <stddef.h>

typedef void (*net_line_fn)(int cid, char *line);   /* cid = chi so ket noi 0..MAX_CLIENTS-1 */
typedef void (*net_toolong_fn)(int cid);

int  net_listen(int port);                  /* socket non-blocking, SO_REUSEADDR; -1 neu loi */
void net_init(int listen_fd, net_line_fn on_line, net_toolong_fn on_too_long);
/* fd (non-blocking) duoc poll cung; khi doc duoc thi chi xa het byte (dung de
 * danh thuc poll, vd self-pipe cua signal). -1 = khong dung. Nguoi goi tu close(). */
void net_set_wakeup_fd(int fd);
int  net_poll_once(int timeout_ms);         /* 1 vong poll; -1 neu poll loi (khong phai EINTR) */
/* on_open: sau khi accept vao slot. on_close: dung 1 lan, ngay luc net_close
 * danh dau dong (truoc khi slot duoc don), ke ca khi dong do EOF/loi/DROP_SLOW.
 * Khong goi cho ket noi bi tu choi SERVER_FULL. net_shutdown cung goi on_close
 * cho moi ket noi con mo.
 * Hook KHONG duoc goi net_send_line/net_close tren chinh cid do. */
typedef void (*net_conn_fn)(int cid);
void net_set_hooks(net_conn_fn on_open, net_conn_fn on_close);
/* Them line + "\n" vao hang doi ra. -1 neu cid dang dong/da dong; neu hang doi
 * vuot OUTQ_LIMIT (client khong doc) hoac het bo nho -> net_close(cid) va tra -1. */
int  net_send_line(int cid, const char *line);
int  net_sendf(int cid, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* Them dung len byte tho vao cung hang doi (khong them '\n'), cung quy tac
 * OUTQ_LIMIT nhu net_send_line. len = 0 -> 0. */
int  net_send_raw(int cid, const void *data, size_t len);
/* Chi danh dau; cuoi vong poll moi gui not hang doi ra (1 lan, khong chan),
 * SHUT_WR, xa bo dem vao roi close(). */
void net_close(int cid);
int  net_is_open(int cid);                  /* 1 neu slot dang dung va chua bi danh dau dong */
const char *net_peer(int cid);              /* "ip:port"; NULL neu slot trong */
void net_shutdown(void);                    /* dong het fd, giai phong bo dem */

#endif
