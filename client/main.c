/* Client terminal: ./bin/client [host] [port]
 * Vong poll tren stdin + socket. Socket chi duoc doc o read_sock():
 * che do dong (lb_feed) hoac che do byte khi dang nhan file (fr_feed). */
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../common/util.h"
#include "commands.h"
#include "filerecv.h"
#include "game_view.h"
#include "history.h"
#include "online.h"
#include "ui.h"

#define QUIT_DRAIN_MS 500   /* sau /exit: cho nhan not phan hoi */

typedef struct {
    int     sock;
    int     quitting;       /* /exit hoac stdin EOF */
    int     lost;           /* mat ket noi toi server */
    int     desync;         /* khong con biet ranh gioi dong -> ngat */
    LineBuf from_sock;
    LineBuf from_stdin;
    OnlineAcc online;       /* gom OK|ONLINE nhieu dong */
    GameView view;          /* pha, vai, song/chet cua van */
    FileRecv file;          /* file dang nhan */
} Client;

static int connect_to(const char *host, const char *port)
{
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    int rc = getaddrinfo(host, port, &hints, &res);
    if (rc != 0) {
        ui_info("Khong phan giai duoc %s: %s", host, gai_strerror(rc));
        return -1;
    }
    int fd = -1;
    for (struct addrinfo *ai = res; ai != NULL; ai = ai->ai_next) {
        fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (fd < 0) continue;
        if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) break;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    if (fd < 0) ui_info("Khong ket noi duoc %s:%s (%s)", host, port, strerror(errno));
    return fd;
}

/* Gui het n byte (socket blocking, dong ngan). */
static int send_all(int sock, const char *s, size_t n)
{
    while (n > 0) {
        ssize_t w = send(sock, s, n, MSG_NOSIGNAL);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        s += w;
        n -= (size_t)w;
    }
    return 0;
}

static int on_stdin_line(void *ctx, char *line, int too_long)
{
    Client *c = ctx;
    if (too_long) {
        ui_info("Dong qua dai (toi da %d byte), bo qua", MAX_LINE);
        return 0;
    }
    char out[MAX_LINE + 2];
    ClAction act = cmd_translate(line, gv_phase(&c->view), out, sizeof out - 1);
    if (act == CL_STATUS) {
        char st[1024];
        gv_status(&c->view, util_now_ms(), st, sizeof st);
        ui_info("%s", st);
        return 0;
    }
    if (act == CL_QUIT) {
        c->quitting = 1;
        return 1;                       /* bo qua phan con lai cua stdin */
    }
    if (act != CL_SEND) {
        if (out[0] != '\0') ui_info("%s", out);
        return 0;
    }
    size_t n = strlen(out);
    out[n++] = '\n';
    if (send_all(c->sock, out, n) < 0) {
        c->lost = 1;
        return 1;
    }
    return 0;
}

/* Dong FILE_BEGIN / FILE_END (thay bang thong bao). Tra 1 neu da xu ly. */
static int file_line(Client *c, const char *line)
{
    char msg[256] = "";
    int rc = c->file.active ? fr_end(&c->file, line, msg, sizeof msg)
                            : fr_begin(&c->file, line, msg, sizeof msg);
    if (msg[0] != '\0') ui_info("%s", msg);
    if (rc < 0) c->desync = 1;
    return rc != 0;
}

static int on_sock_line(void *ctx, char *line, int too_long)
{
    Client *c = ctx;
    if (too_long) {
        ui_info("Server gui dong qua dai, bo qua");
        if (c->file.active) c->desync = 1;   /* cho FILE_END ma gap rac */
        return c->desync;
    }
    /* dung lb_feed: byte sau FILE_BEGIN khong duoc tach dong */
    if (file_line(c, line)) return 1;
    char msg[ONLINE_MAX_NAMES * 24 + 64];
    char hist[HISTORY_TEXT_MAX];
    int done = 0;
    gv_feed(&c->view, line, util_now_ms());
    if (online_feed(&c->online, line, msg, sizeof msg, &done)) {
        if (done) ui_info("%s", msg);       /* ONLINE: chi in dong tong hop */
    } else if (history_format(line, hist, sizeof hist)) {
        ui_info("%s", hist);
    } else {
        ui_show_line(line);
    }
    return 0;
}

/* Chia 1 goi giua che do byte va che do dong. Tra -1 neu lech luong. */
static int feed_sock(Client *c, const char *d, size_t n)
{
    size_t off = 0;
    while (off < n && !c->desync) {
        if (fr_want(&c->file) > 0)
            off += fr_feed(&c->file, d + off, n - off);
        else
            off += lb_feed(&c->from_sock, d + off, n - off, on_sock_line, c);
    }
    return c->desync ? -1 : 0;
}

/* Doc socket: noi DUY NHAT doc socket. Tra -1 khi EOF/loi/lech luong. */
static int read_sock(Client *c)
{
    char buf[4096];
    ssize_t r = recv(c->sock, buf, sizeof buf, 0);
    if (r > 0) return feed_sock(c, buf, (size_t)r);
    if (r < 0 && (errno == EINTR || errno == EAGAIN)) return 0;
    LineBuf *lb = &c->from_sock;         /* in not dong cuoi thieu '\n' */
    /* dang nhan file: phan do dang la FILE_END cut, khong in */
    if (lb->len > 0 && !lb->discarding && !c->file.active) {
        lb->buf[lb->len] = '\0';
        ui_show_line(lb->buf);
        lb->len = 0;
    }
    return -1;
}

/* EOF stdin: xu ly not dong cuoi thieu '\n' roi thoat. */
static void stdin_eof(Client *c)
{
    LineBuf *lb = &c->from_stdin;
    if (lb->len > 0 && !lb->discarding) {
        lb->buf[lb->len] = '\0';
        lb->len = 0;
        on_stdin_line(c, lb->buf, 0);
    }
    c->quitting = 1;
}

static void read_stdin(Client *c)
{
    char buf[4096];
    ssize_t r = read(STDIN_FILENO, buf, sizeof buf);
    if (r == 0) stdin_eof(c);
    else if (r > 0) lb_feed(&c->from_stdin, buf, (size_t)r, on_stdin_line, c);
    else if (errno != EINTR) stdin_eof(c);
}

/* fd 0 da dong luc khoi dong -> mo /dev/null vao, de socket khong lay fd 0
 * (neu khong, "stdin" chinh la socket va poll quay vong voi POLLNVAL). */
static void ensure_stdin(void)
{
    if (fcntl(STDIN_FILENO, F_GETFD) >= 0) return;
    int fd = open("/dev/null", O_RDONLY);
    if (fd > STDIN_FILENO) close(fd);   /* khong the xay ra khi fd 0 trong */
}

static long ms_until(const struct timespec *t)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    long ms = (t->tv_sec - now.tv_sec) * 1000L + (t->tv_nsec - now.tv_nsec) / 1000000L;
    return ms < 0 ? 0 : ms;
}

/* Sau /exit: chi poll socket them toi da QUIT_DRAIN_MS de nhan not phan hoi. */
static void drain_before_quit(Client *c)
{
    struct timespec end;
    clock_gettime(CLOCK_MONOTONIC, &end);
    end.tv_sec += QUIT_DRAIN_MS / 1000;
    end.tv_nsec += (QUIT_DRAIN_MS % 1000) * 1000000L;
    if (end.tv_nsec >= 1000000000L) { end.tv_sec++; end.tv_nsec -= 1000000000L; }

    long left;
    while ((left = ms_until(&end)) > 0) {
        struct pollfd p = { .fd = c->sock, .events = POLLIN };
        int n = poll(&p, 1, (int)left);
        if (n < 0 && errno != EINTR) return;
        if (n > 0 && read_sock(c) < 0) return;
    }
}

/* In nhac dem nguoc neu toi moc; tra timeout cho poll. */
static int countdown(Client *c)
{
    char msg[128];
    long long now = util_now_ms();
    if (gv_tick(&c->view, now, msg, sizeof msg)) ui_info("%s", msg);
    return gv_poll_timeout(&c->view, now);
}

/* Vong chinh. Tra ma thoat cua chuong trinh. */
static int run(Client *c)
{
    ui_info("Da ket noi. Go /help de xem lenh.");
    while (!c->quitting && !c->lost) {
        struct pollfd p[2] = {
            { .fd = STDIN_FILENO, .events = POLLIN },
            { .fd = c->sock,      .events = POLLIN },
        };
        if (poll(p, 2, countdown(c)) < 0) {
            if (errno == EINTR) continue;
            ui_info("poll loi: %s", strerror(errno));
            return 1;
        }
        if (p[1].revents & POLLNVAL) c->lost = 1;
        else if (p[1].revents & (POLLIN | POLLHUP | POLLERR)) {
            if (read_sock(c) < 0) c->lost = 1;
        }
        if (c->lost) break;
        if (p[0].revents & POLLNVAL) stdin_eof(c);
        else if (p[0].revents & (POLLIN | POLLHUP | POLLERR)) read_stdin(c);
    }
    if (c->lost) {
        ui_info("Mat ket noi toi server");
        return 1;
    }
    drain_before_quit(c);
    return 0;
}

int main(int argc, char **argv)
{
    const char *host = argc > 1 ? argv[1] : "127.0.0.1";
    char port[16];
    snprintf(port, sizeof port, "%d", PORT);
    if (argc > 2) snprintf(port, sizeof port, "%s", argv[2]);
    if (argc > 3) {
        fprintf(stderr, "Cach dung: %s [host] [port]\n", argv[0]);
        return 2;
    }
    signal(SIGPIPE, SIG_IGN);
    ensure_stdin();

    Client c;
    memset(&c, 0, sizeof c);
    lb_init(&c.from_sock);
    lb_init(&c.from_stdin);
    online_init(&c.online);
    gv_init(&c.view);
    fr_init(&c.file);
    c.sock = connect_to(host, port);
    if (c.sock < 0) return 1;

    int rc = run(&c);
    if (c.file.active)                 /* moi duong thoat: khong de lai .part */
        ui_info("Ket noi dong khi chua nhan du file, da bo file dang nhan");
    fr_abort(&c.file);
    close(c.sock);
    return rc;
}
