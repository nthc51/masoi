/* Test server/net.c trong cung tien trinh: dong tre, dung lai slot,
 * gioi han doc 64 KB / vong. Khong link dispatch.c. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../server/net.h"

static int g_checks, g_fails;

#define CHECK(cond) do { \
        g_checks++; \
        if (!(cond)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

/* ---- handler ghi lai cac dong ---- */
#define MAX_REC 16
static char g_rec[MAX_REC][16];
static int  g_nrec;          /* so dong da ghi (chi ghi MAX_REC dong dau) */
static long g_nlines;        /* tong so dong nhan duoc */
static int  g_last_cid = -1;
static int  g_bye_cid = -1;
static int  g_send_after_close = 0;

static void on_line(int cid, char *line)
{
    g_nlines++;
    g_last_cid = cid;
    if (g_nrec < MAX_REC) {
        snprintf(g_rec[g_nrec], sizeof g_rec[g_nrec], "%s", line);
        g_nrec++;
    }
    if (strcmp(line, "BYE") == 0) {
        g_bye_cid = cid;
        net_close(cid);
        g_send_after_close = net_send_line(cid, "X");
    } else if (strncmp(line, "KILL ", 5) == 0) {
        /* dong ket noi KHAC tu handler (giong kick phien cu) */
        int other = atoi(line + 5);
        net_send_line(other, "KICKED");
        net_close(other);
    } else if (strcmp(line, "QUIT") == 0) {
        net_send_line(cid, "BYE");   /* xep hang roi dong ngay: phai duoc gui not */
        net_close(cid);
    }
}

static void on_too_long(int cid)
{
    (void)cid;
}

static void rec_reset(void)
{
    g_nrec = 0;
    g_nlines = 0;
    g_last_cid = -1;
}

static int g_port;

static int connect_client(void)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)g_port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a) < 0) {
        perror("connect");
        exit(2);
    }
    return fd;
}

static void rounds(int n)
{
    for (int i = 0; i < n; i++) net_poll_once(100);
}

/* ---- tests ---- */
static void test_close_mid_batch(void)
{
    rec_reset();
    int c = connect_client();
    const char *msg = "PING\nBYE\nPING\nPING\n";
    CHECK(send(c, msg, strlen(msg), 0) == (ssize_t)strlen(msg));
    rounds(3);

    CHECK(g_nrec == 2);
    CHECK(g_nrec >= 1 && strcmp(g_rec[0], "PING") == 0);
    CHECK(g_nrec >= 2 && strcmp(g_rec[1], "BYE") == 0);
    CHECK(g_bye_cid >= 0);
    CHECK(g_send_after_close == -1);
    CHECK(net_is_open(g_bye_cid) == 0);
    CHECK(net_peer(g_bye_cid) == NULL);
    CHECK(net_send_line(g_bye_cid, "Y") == -1);

    char b[16];
    CHECK(recv(c, b, sizeof b, 0) == 0);   /* EOF, khong co du lieu */
    close(c);
}

/* Dong ngay sau khi xep hang: du lieu van toi client roi moi EOF.
 * Sau QUIT gui them PAD_BYTES (> 1 lan recv 16 KB cua handle_read), nen khi
 * don slot van con byte chua doc trong kernel: server phai xa, khong RST. */
#define PAD_BYTES 30000
static void test_flush_on_close(void)
{
    rec_reset();
    int c = connect_client();
    static char msg[5 + PAD_BYTES];
    memcpy(msg, "QUIT\n", 5);
    for (size_t i = 5; i < sizeof msg; i += 5) memcpy(msg + i, "PING\n", 5);
    CHECK(send(c, msg, sizeof msg, 0) == (ssize_t)sizeof msg);
    rounds(3);
    CHECK(g_nrec == 1 && strcmp(g_rec[0], "QUIT") == 0);

    char b[64];
    size_t got = 0;
    for (;;) {
        ssize_t r = recv(c, b + got, sizeof b - 1 - got, 0);
        if (r <= 0) {   /* EOF sach (0), khong phai ECONNRESET */
            CHECK(r == 0);
            if (r < 0) printf("  recv: %s\n", strerror(errno));
            break;
        }
        got += (size_t)r;
        if (got >= sizeof b - 1) break;
    }
    b[got] = '\0';
    CHECK(strcmp(b, "BYE\n") == 0);
    /* Linux: recv tra 0 sau FIN ke ca khi RST den sau, nen kiem tra them
     * SO_ERROR: RST (do close() khi con byte chua doc) dat loi o day. */
    int err = -1;
    socklen_t el = sizeof err;
    CHECK(getsockopt(c, SOL_SOCKET, SO_ERROR, &err, &el) == 0 && err == 0);
    if (err != 0) printf("  SO_ERROR: %s\n", strerror(err));
    close(c);
}

static void test_slot_reuse(void)
{
    rec_reset();
    int c = connect_client();
    CHECK(send(c, "PING\n", 5, 0) == 5);
    rounds(3);
    CHECK(g_nrec == 1 && strcmp(g_rec[0], "PING") == 0);
    CHECK(g_last_cid >= 0);
    CHECK(g_last_cid >= 0 && net_peer(g_last_cid) != NULL);
    CHECK(g_last_cid >= 0 && net_is_open(g_last_cid) == 1);
    int old_cid = g_last_cid;
    close(c);
    rounds(2);   /* server thay EOF va don slot */
    CHECK(old_cid >= 0 && net_peer(old_cid) == NULL);

    /* ket noi moi phai nhan lai dung slot vua giai phong (slot trong thap nhat) */
    rec_reset();
    int c2 = connect_client();
    CHECK(send(c2, "PING\n", 5, 0) == 5);
    rounds(3);
    CHECK(g_nrec == 1);
    CHECK(g_last_cid == old_cid);
    if (g_last_cid != old_cid) printf("  new cid %d, old cid %d\n", g_last_cid, old_cid);
    CHECK(net_is_open(old_cid) == 1);
    close(c2);
    rounds(2);
    CHECK(net_peer(old_cid) == NULL);
}

/* Handler cua ket noi A dong ket noi B (kick phien cu) trong cung vong poll ma
 * B cung co dong cho doc: cac dong cua B khong duoc xu ly, B van nhan "KICKED"
 * truoc EOF. A co cid nho hon nen duoc xu ly truoc B trong vong poll. */
static int learn_cid(int fd)
{
    rec_reset();
    CHECK(send(fd, "PING\n", 5, 0) == 5);
    rounds(2);
    return g_last_cid;
}

static void test_close_other_mid_round(void)
{
    int a = connect_client();
    int ca = learn_cid(a);
    int b = connect_client();
    int cb = learn_cid(b);
    CHECK(ca >= 0 && cb > ca);

    rec_reset();
    char kill[32];
    int kn = snprintf(kill, sizeof kill, "KILL %d\n", cb);
    CHECK(send(b, "PING\nPING\n", 10, 0) == 10);
    CHECK(send(a, kill, (size_t)kn, 0) == kn);
    struct timespec ts = { 0, 100 * 1000 * 1000 };
    nanosleep(&ts, NULL);                    /* ca 2 deu san sang doc trong 1 vong */
    net_poll_once(100);
    CHECK(g_nrec == 1 && strncmp(g_rec[0], "KILL", 4) == 0);
    if (g_nrec != 1) printf("  %d lines handled\n", g_nrec);
    rounds(2);
    CHECK(g_nrec == 1);

    char buf[64];
    size_t got = 0;
    for (;;) {
        ssize_t r = recv(b, buf + got, sizeof buf - 1 - got, 0);
        if (r <= 0) { CHECK(r == 0); break; }
        got += (size_t)r;
        if (got >= sizeof buf - 1) break;
    }
    buf[got] = '\0';
    CHECK(strcmp(buf, "KICKED\n") == 0);
    close(b);
    close(a);
    rounds(2);
}

/* net_send_raw: byte tho chung hang doi voi net_send_line, khong them '\n'. */
#define RAW_BYTES 5000
static void test_send_raw(void)
{
    int fd = connect_client();
    int cid = learn_cid(fd);
    CHECK(cid >= 0);

    static char raw[RAW_BYTES];
    for (int i = 0; i < RAW_BYTES; i++) raw[i] = (char)(i % 251);   /* co '\0', '\n' */
    CHECK(net_send_raw(cid, raw, 0) == 0);
    CHECK(net_send_line(cid, "A") == 0);
    CHECK(net_send_raw(cid, raw, sizeof raw) == 0);
    CHECK(net_send_line(cid, "B") == 0);
    rounds(3);

    static char want[RAW_BYTES + 4], got[RAW_BYTES + 4];
    memcpy(want, "A\n", 2);
    memcpy(want + 2, raw, RAW_BYTES);
    memcpy(want + 2 + RAW_BYTES, "B\n", 2);
    size_t n = 0;
    while (n < sizeof got) {
        ssize_t r = recv(fd, got + n, sizeof got - n, 0);
        if (r <= 0) break;
        n += (size_t)r;
    }
    CHECK(n == sizeof got && memcmp(got, want, sizeof got) == 0);

    /* dung bang OUTQ_LIMIT thi duoc, them 1 byte thi ngat */
    char *big = calloc(1, OUTQ_LIMIT);
    CHECK(big != NULL);
    if (big) {
        CHECK(net_send_raw(cid, big, OUTQ_LIMIT) == 0);
        CHECK(net_send_raw(cid, big, 1) == -1);
        CHECK(net_is_open(cid) == 0);
        CHECK(net_send_raw(cid, big, 1) == -1);
    }
    free(big);
    rounds(2);
    CHECK(net_peer(cid) == NULL);
    CHECK(recv(fd, got, sizeof got, 0) <= 0);   /* khong gui not */
    close(fd);
}

#define BUDGET_TOTAL 200000
/* gui tiep phan con lai, khong chan; tra ve tong da gui */
static size_t pump(int fd, const char *data, size_t sent)
{
    while (sent < BUDGET_TOTAL) {
        ssize_t r = send(fd, data + sent, BUDGET_TOTAL - sent, 0);
        if (r > 0) { sent += (size_t)r; continue; }
        if (r < 0 && errno == EINTR) continue;
        break;   /* EAGAIN: bo dem day, gui tiep o vong sau */
    }
    return sent;
}

static void test_read_budget(void)
{
    char *data = malloc(BUDGET_TOTAL);
    for (size_t i = 0; i < BUDGET_TOTAL; i += 5) memcpy(data + i, "PING\n", 5);

    int c = connect_client();
    rounds(1);                                   /* accept */
    rec_reset();
    fcntl(c, F_SETFL, fcntl(c, F_GETFL) | O_NONBLOCK);
    size_t sent = pump(c, data, 0);
    CHECK(sent >= READ_BUDGET);

    net_poll_once(100);
    CHECK(g_nlines == READ_BUDGET / 5);
    if (g_nlines != READ_BUDGET / 5)
        printf("  round 1: %ld lines (sent %zu)\n", g_nlines, sent);

    for (int i = 0; i < 200 && g_nlines < BUDGET_TOTAL / 5; i++) {
        sent = pump(c, data, sent);
        net_poll_once(100);
    }
    CHECK(sent == BUDGET_TOTAL);
    CHECK(g_nlines == BUDGET_TOTAL / 5);
    close(c);
    rounds(2);
    free(data);
}

int main(void)
{
    int lfd = net_listen(0);
    if (lfd < 0) { perror("net_listen"); return 2; }
    struct sockaddr_in a;
    socklen_t al = sizeof a;
    if (getsockname(lfd, (struct sockaddr *)&a, &al) < 0) { perror("getsockname"); return 2; }
    g_port = ntohs(a.sin_port);
    net_init(lfd, on_line, on_too_long);

    test_close_mid_batch();
    test_flush_on_close();
    test_slot_reuse();
    test_close_other_mid_round();
    test_read_budget();
    test_send_raw();

    net_shutdown();
    printf("test_net_close: %d/%d PASS\n", g_checks - g_fails, g_checks);
    return g_fails ? 1 : 0;
}
