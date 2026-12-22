/* Vong poll 1 luong: accept, doc (toi da READ_BUDGET / ket noi / vong),
 * ghi khi POLLOUT, dong tre o cuoi vong (gui not 1 lan roi moi close). */
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "logger.h"
#include "net.h"

typedef struct {
    int     fd;          /* -1 = slot trong */
    int     closing;     /* da danh dau dong, cho cuoi vong */
    int     no_flush;    /* bi ngat vi hang doi ra day: khong gui not */
    char    peer[48];
    LineBuf in;
    char   *out;
    size_t  out_len, out_cap;
} Conn;

static Conn            g_conns[MAX_CLIENTS];
static int             g_listen_fd = -1;
static int             g_wakeup_fd = -1;   /* dau doc self-pipe (main.c) */
static int             g_spare_fd = -1;    /* fd du phong cho EMFILE/ENFILE */
static net_line_fn     g_on_line;
static net_toolong_fn  g_on_too_long;
static net_conn_fn     g_on_open, g_on_close;

static int valid_cid(int cid) { return cid >= 0 && cid < MAX_CLIENTS; }

static void slot_reset(Conn *c)
{
    c->fd = -1;
    c->closing = 0;
    c->no_flush = 0;
    c->peer[0] = '\0';
    lb_init(&c->in);
    c->out = NULL;
    c->out_len = c->out_cap = 0;
}

static int set_nonblock(int fd)
{
    int fl = fcntl(fd, F_GETFL);
    if (fl < 0) return -1;
    return fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

int net_listen(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one) < 0 ||
        bind(fd, (struct sockaddr *)&a, sizeof a) < 0 ||
        listen(fd, SOMAXCONN) < 0 || set_nonblock(fd) < 0) {
        int e = errno;
        close(fd);
        errno = e;
        return -1;
    }
    return fd;
}

void net_init(int listen_fd, net_line_fn on_line, net_toolong_fn on_too_long)
{
    g_listen_fd = listen_fd;
    g_on_line = on_line;
    g_on_too_long = on_too_long;
    for (int i = 0; i < MAX_CLIENTS; i++) slot_reset(&g_conns[i]);
    if (g_spare_fd < 0) g_spare_fd = open("/dev/null", O_RDONLY);
}

void net_set_wakeup_fd(int fd)
{
    g_wakeup_fd = fd;
}

/* ---- hang doi ra ---- */
/* Dam bao con cho cho 'msg' byte thong diep (+ 'extra' byte tam).
 * Vuot OUTQ_LIMIT -> ngat client (khong gui not); het bo nho -> ngat. Tra -1 khi ngat. */
static int outq_reserve(int cid, size_t msg, size_t extra)
{
    Conn *c = &g_conns[cid];
    if (msg > OUTQ_LIMIT - c->out_len) {   /* out_len <= OUTQ_LIMIT luon dung */
        log_event(c->peer, NULL, "DROP_SLOW", "outq=%zu", c->out_len);
        c->no_flush = 1;
        net_close(cid);
        return -1;
    }
    size_t need = c->out_len + msg + extra;   /* <= OUTQ_LIMIT + extra, khong tran */
    if (need <= c->out_cap) return 0;
    size_t cap = c->out_cap ? c->out_cap : 1024;
    while (cap < need) cap = cap > SIZE_MAX / 2 ? need : cap * 2;
    char *p = realloc(c->out, cap);
    if (p == NULL) {
        net_close(cid);
        return -1;
    }
    c->out = p;
    c->out_cap = cap;
    return 0;
}

int net_send_line(int cid, const char *line)
{
    if (!net_is_open(cid) || line == NULL) return -1;
    Conn *c = &g_conns[cid];
    size_t len = strlen(line);
    if (len >= SIZE_MAX - 1 || outq_reserve(cid, len + 1, 0) < 0) return -1;
    memcpy(c->out + c->out_len, line, len);
    c->out[c->out_len + len] = '\n';
    c->out_len += len + 1;
    return 0;
}

int net_send_raw(int cid, const void *data, size_t len)
{
    if (!net_is_open(cid)) return -1;
    if (len == 0) return 0;
    if (data == NULL || outq_reserve(cid, len, 0) < 0) return -1;
    Conn *c = &g_conns[cid];
    memcpy(c->out + c->out_len, data, len);
    c->out_len += len;
    return 0;
}

int net_sendf(int cid, const char *fmt, ...)
{
    if (!net_is_open(cid) || fmt == NULL) return -1;
    Conn *c = &g_conns[cid];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    /* +2: '\n' va '\0' cua vsnprintf */
    if (n < 0 || outq_reserve(cid, (size_t)n + 1, 1) < 0) return -1;
    va_start(ap, fmt);
    vsnprintf(c->out + c->out_len, (size_t)n + 1, fmt, ap);
    va_end(ap);
    c->out[c->out_len + (size_t)n] = '\n';
    c->out_len += (size_t)n + 1;
    return 0;
}

void net_close(int cid)
{
    if (!valid_cid(cid) || g_conns[cid].fd < 0 || g_conns[cid].closing) return;
    g_conns[cid].closing = 1;
    if (g_on_close) g_on_close(cid);   /* dung 1 lan: luc closing 0 -> 1 */
}

void net_set_hooks(net_conn_fn on_open, net_conn_fn on_close)
{
    g_on_open = on_open;
    g_on_close = on_close;
}

int net_is_open(int cid)
{
    return valid_cid(cid) && g_conns[cid].fd >= 0 && !g_conns[cid].closing;
}

const char *net_peer(int cid)
{
    if (!valid_cid(cid) || g_conns[cid].fd < 0) return NULL;
    return g_conns[cid].peer;
}

/* ---- cac buoc cua 1 vong poll ---- */
static int free_slot(void)
{
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (g_conns[i].fd < 0) return i;
    return -1;
}

/* Het slot: bao 1 lan (khong chan) roi dong ngay; chua co slot nen khong dong tre. */
static void reject_full(int fd)
{
    char msg[64];
    int n = snprintf(msg, sizeof msg, "ERR|%s|%s|Server day\n", PROTO_NO_CMD, E_SERVER_FULL);
    if (n > 0 && (size_t)n < sizeof msg)
        (void)send(fd, msg, (size_t)n, MSG_NOSIGNAL | MSG_DONTWAIT);
    close(fd);
}

/* EMFILE/ENFILE: nha fd du phong, accept roi dong ngay ket noi do, lay lai
 * fd du phong. Tranh poll quay 100% CPU vi listen fd luon san sang doc.
 * Tra 1 neu da bo duoc 1 ket noi (thu accept tiep), 0 neu khong. */
static int shed_one_conn(void)
{
    if (g_spare_fd < 0) return 0;
    close(g_spare_fd);
    int fd = accept(g_listen_fd, NULL, NULL);
    if (fd >= 0) close(fd);
    g_spare_fd = open("/dev/null", O_RDONLY);
    return fd >= 0;
}

/* Phat hien dau kia mat mang ma khong dong ket noi. Loi thi thoi, van dung duoc. */
static void set_keepalive(int fd)
{
    int on = 1, idle = KEEPALIVE_IDLE, intvl = KEEPALIVE_INTVL, cnt = KEEPALIVE_CNT;
    unsigned int user_ms = KEEPALIVE_USER_MS;
    (void)setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &on, sizeof on);
    (void)setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof idle);
    (void)setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof intvl);
    (void)setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &cnt, sizeof cnt);
    (void)setsockopt(fd, IPPROTO_TCP, TCP_USER_TIMEOUT, &user_ms, sizeof user_ms);
}

static void accept_all(void)
{
    for (;;) {
        struct sockaddr_in a;
        socklen_t al = sizeof a;
        int fd = accept(g_listen_fd, (struct sockaddr *)&a, &al);
        if (fd < 0) {
            if (errno == EINTR || errno == ECONNABORTED) continue;
            if ((errno == EMFILE || errno == ENFILE) && shed_one_conn()) continue;
            return;   /* EAGAIN hoac loi khac: thu lai vong sau */
        }
        int cid = free_slot();
        if (cid < 0) {
            reject_full(fd);
            continue;
        }
        if (set_nonblock(fd) < 0) {
            close(fd);
            continue;
        }
        set_keepalive(fd);
        Conn *c = &g_conns[cid];
        slot_reset(c);
        c->fd = fd;
        char ip[INET_ADDRSTRLEN] = "?";
        inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip);
        snprintf(c->peer, sizeof c->peer, "%s:%u", ip, (unsigned)ntohs(a.sin_port));
        if (g_on_open) g_on_open(cid);
    }
}

/* Callback cua lb_feed; ctx tro toi cid. Tra 1 de dung khi ket noi da dong. */
static int feed_cb(void *ctx, char *line, int too_long)
{
    int cid = *(int *)ctx;
    if (too_long) {
        if (g_on_too_long) g_on_too_long(cid);
    } else if (g_on_line) {
        g_on_line(cid, line);
    }
    return g_conns[cid].closing ? 1 : 0;
}

static void handle_read(int cid)
{
    Conn *c = &g_conns[cid];
    char buf[16384];
    size_t total = 0;
    while (total < READ_BUDGET && !c->closing) {
        size_t want = READ_BUDGET - total;
        if (want > sizeof buf) want = sizeof buf;
        ssize_t r = recv(c->fd, buf, want, 0);
        if (r > 0) {
            total += (size_t)r;
            lb_feed(&c->in, buf, (size_t)r, feed_cb, &cid);
            continue;
        }
        if (r < 0 && errno == EINTR) continue;
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return;
        net_close(cid);   /* r == 0 (EOF) hoac loi recv */
        return;
    }
}

static void handle_write(int cid)
{
    Conn *c = &g_conns[cid];
    size_t done = 0;
    while (done < c->out_len) {
        ssize_t r = send(c->fd, c->out + done, c->out_len - done, MSG_NOSIGNAL);
        if (r > 0) { done += (size_t)r; continue; }
        if (r < 0 && errno == EINTR) continue;
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
        net_close(cid);
        break;
    }
    if (done > 0) {
        memmove(c->out, c->out + done, c->out_len - done);
        c->out_len -= done;
    }
}

#define DRAIN_LIMIT (64 * 1024)

/* Dong 1 ket noi: gui not hang doi ra (1 lan, khong chan), SHUT_WR, doc bo
 * phan vao con lai (co gioi han) de close() khong sinh RST lam mat du lieu vua gui. */
static void conn_finish(Conn *c)
{
    if (!c->no_flush) {
        if (c->out_len > 0)
            (void)send(c->fd, c->out, c->out_len, MSG_NOSIGNAL | MSG_DONTWAIT);
        shutdown(c->fd, SHUT_WR);
        char buf[4096];
        size_t total = 0;
        while (total < DRAIN_LIMIT) {
            ssize_t r = recv(c->fd, buf, sizeof buf, MSG_DONTWAIT);
            if (r > 0) { total += (size_t)r; continue; }
            if (r < 0 && errno == EINTR) continue;
            break;   /* EOF, EAGAIN hoac loi */
        }
    }
    close(c->fd);
    free(c->out);
    slot_reset(c);
}

static void reap_closed(void)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        Conn *c = &g_conns[i];
        if (c->fd >= 0 && c->closing) conn_finish(c);
    }
}

/* Doc het byte trong self-pipe; chi de danh thuc poll. */
static void drain_wakeup(void)
{
    char buf[64];
    for (;;) {
        ssize_t r = read(g_wakeup_fd, buf, sizeof buf);
        if (r > 0) continue;
        if (r < 0 && errno == EINTR) continue;
        return;
    }
}

#define PCID_LISTEN (-1)
#define PCID_WAKEUP (-2)
static struct pollfd g_pfd[MAX_CLIENTS + 2];
static int           g_pcid[MAX_CLIENTS + 2];

static int build_pollset(void)
{
    int n = 0;
    g_pfd[n].fd = g_listen_fd;
    g_pfd[n].events = POLLIN;
    g_pcid[n++] = PCID_LISTEN;
    if (g_wakeup_fd >= 0) {
        g_pfd[n].fd = g_wakeup_fd;
        g_pfd[n].events = POLLIN;
        g_pcid[n++] = PCID_WAKEUP;
    }
    for (int i = 0; i < MAX_CLIENTS; i++) {
        Conn *c = &g_conns[i];
        if (c->fd < 0 || c->closing) continue;
        g_pfd[n].fd = c->fd;
        g_pfd[n].events = (short)(POLLIN | (c->out_len > 0 ? POLLOUT : 0));
        g_pcid[n++] = i;
    }
    return n;
}

int net_poll_once(int timeout_ms)
{
    int n = build_pollset();
    int r = poll(g_pfd, (nfds_t)n, timeout_ms);
    if (r < 0) {
        int e = errno;
        reap_closed();
        errno = e;
        return e == EINTR ? 0 : -1;
    }

    for (int k = 0; k < n; k++) {
        int cid = g_pcid[k];
        short ev = g_pfd[k].revents;
        if (cid == PCID_LISTEN) {
            if (ev & POLLIN) accept_all();
            continue;
        }
        if (cid == PCID_WAKEUP) {
            if (ev & POLLIN) drain_wakeup();
            continue;
        }
        if (ev & POLLIN) handle_read(cid);
        else if (ev & (POLLERR | POLLHUP | POLLNVAL)) net_close(cid);
        if ((ev & POLLOUT) && !g_conns[cid].closing) handle_write(cid);
    }
    reap_closed();
    return r;
}

void net_shutdown(void)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        Conn *c = &g_conns[i];
        if (c->fd < 0) continue;
        net_close(i);                     /* bao hook (log DISCONNECT) dung 1 lan */
        conn_finish(c);                   /* gui not nhu dong binh thuong */
    }
    if (g_listen_fd >= 0) close(g_listen_fd);
    g_listen_fd = -1;
    if (g_spare_fd >= 0) close(g_spare_fd);
    g_spare_fd = -1;
    g_wakeup_fd = -1;   /* fd cua main.c, main.c tu dong */
}
