/* Test tiep quan khi phien cu day hang doi (DROP_SLOW ngay luc gui KICKED):
 * on_end KHONG duoc goi cho phien bi tiep quan. Xac dinh, khong qua mang that
 * (hang doi ra chi duoc xa o cuoi vong poll). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../common/config.h"
#include "../server/net.h"
#include "../server/session.h"

static int g_checks, g_fails;
#define CHECK(cond) do { \
        g_checks++; \
        if (!(cond)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

static int g_last_cid = -1, g_end_calls, g_end_lost = -1, g_filled_open = -1;

static void on_end(int cid, const char *user, int lost)
{
    (void)cid;
    (void)user;
    g_end_calls++;
    g_end_lost = lost;
}

static void fill_queue(int cid)
{
    static char big[1024];
    memset(big, 'x', sizeof big);
    big[1000] = '\0';
    for (int i = 0; i < 261; i++) {            /* 261 * 1001 = 261261 byte */
        net_send_line(cid, big);
    }
    big[838] = '\0';                           /* them 839 byte: con 44 < KICKED (47) */
    net_send_line(cid, big);
    g_filled_open = net_is_open(cid);
}

static void on_line(int cid, char *line)
{
    g_last_cid = cid;
    if (strncmp(line, "LOGIN ", 6) == 0) {
        session_login(cid, line + 6);
    } else if (strncmp(line, "KICKME ", 7) == 0) {
        fill_queue(cid);
        session_login(atoi(line + 7), "ann");
    }
}

static void on_too_long(int cid) { (void)cid; }

static int connect_client(int port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((unsigned short)port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (fd < 0 || connect(fd, (struct sockaddr *)&a, sizeof a) < 0) { perror("connect"); exit(2); }
    return fd;
}

static void rounds(int n) { for (int i = 0; i < n; i++) net_poll_once(100); }

/* Xo token CHAT/WOLF_VOTE: thoi gian do nguoi goi dua vao nen xac dinh. */
static int take(int cid, long long now, int tries)
{
    int ok = 0;
    for (int i = 0; i < tries; i++) ok += session_rate_ok(cid, now);
    return ok;
}

static void test_rate(void)
{
    long long t = 5000000;
    session_on_open(100);
    session_on_open(101);
    CHECK(take(100, t, RATE_BURST) == RATE_BURST);
    CHECK(session_rate_ok(100, t) == 0);             /* lan 11 */
    CHECK(session_rate_first_refusal(100) == 1);
    CHECK(session_rate_ok(100, t + 100) == 0);       /* moi duoc nua token */
    CHECK(session_rate_first_refusal(100) == 0);     /* cung dot */
    CHECK(take(100, t + 200, 3) == 1);               /* 200 ms: dung 1 */
    CHECK(session_rate_first_refusal(100) == 0);
    CHECK(session_rate_ok(100, t + 400) == 1);
    CHECK(session_rate_ok(100, t + 400) == 0);
    CHECK(session_rate_first_refusal(100) == 1);     /* dot moi sau lan duoc */
    CHECK(take(100, t + 3600000LL, 50) == RATE_BURST);
    CHECK(take(101, t, 50) == RATE_BURST);           /* cid khac khong anh huong */
    session_on_open(100);                            /* ket noi moi: day lai */
    CHECK(take(100, t + 3600000LL, 50) == RATE_BURST);
    CHECK(session_rate_ok(-1, t) == 0);
}

/* Tiep quan giu nguyen xo token: khong the lach gioi han bang cach dang nhap lai. */
static void test_takeover_rate(void)
{
    long long t = 9000000;
    session_on_open(100);
    session_on_open(101);
    session_login(100, "zed");
    CHECK(take(100, t, 50) == RATE_BURST);
    session_login(101, "zed");                       /* tiep quan */
    CHECK(session_rate_ok(101, t) == 0);
    CHECK(session_rate_first_refusal(101) == 0);     /* van cung 1 dot */
    CHECK(take(101, t + 400, 50) == 2);              /* hoi binh thuong */
    session_on_open(102);
    session_login(102, "khac");                      /* khong tiep quan: day */
    CHECK(take(102, t + 400, 50) == RATE_BURST);
    session_logout(101);
    session_logout(102);
}

/* Ket noi lai sau khi rot mang (hoac LOGOUT) cung khong duoc day lai xo. */
static void test_reconnect_rate(void)
{
    long long t = 12000000;
    session_on_open(100);
    session_login(100, "zed");
    CHECK(take(100, t, 50) == RATE_BURST);
    session_on_close(100);
    session_on_open(101);
    session_login(101, "ZED");                       /* ten khong phan biet hoa thuong */
    CHECK(session_rate_ok(101, t) == 0);
    CHECK(session_rate_first_refusal(101) == 0);     /* van cung 1 dot */
    CHECK(take(101, t + 400, 50) == 2);
    session_on_open(102);
    session_login(102, "yan");                       /* tai khoan khac: day */
    CHECK(take(102, t + 400, 50) == RATE_BURST);
    session_logout(101);
    session_login(101, "zed");                       /* LOGOUT, cung ket noi */
    CHECK(session_rate_ok(101, t + 400) == 0);
    session_logout(101);
    session_login(101, "xia");                       /* xo theo tai khoan, khong theo cid */
    CHECK(take(101, t + 400, 50) == RATE_BURST);
    /* day bang nho: chi mat muc cu nhat, muc vua ket thuc van con */
    for (int i = 0; i < MAX_CLIENTS; i++) {
        char u[16];
        snprintf(u, sizeof u, "u%d", i);
        session_on_open(103);
        session_login(103, u);
        CHECK(take(103, t, 50) == RATE_BURST);
        session_on_close(103);
    }
    session_on_open(103);
    session_login(103, "u0");
    CHECK(session_rate_ok(103, t) == 0);
    session_on_close(103);
    session_on_open(103);
    session_login(103, "u199");
    CHECK(session_rate_ok(103, t) == 0);
    session_on_close(103);
    session_logout(101);
    session_logout(102);
}

int main(void)
{
    int lfd = net_listen(0);
    if (lfd < 0) { perror("net_listen"); return 2; }
    struct sockaddr_in sa;
    socklen_t sl = sizeof sa;
    if (getsockname(lfd, (struct sockaddr *)&sa, &sl) < 0) return 2;
    int port = ntohs(sa.sin_port);
    session_init();
    session_set_hooks(on_end, NULL);
    net_init(lfd, on_line, on_too_long);
    net_set_hooks(session_on_open, session_on_close);

    int fa = connect_client(port), fb = connect_client(port);
    CHECK(send(fa, "LOGIN ann\n", 10, 0) == 10);
    rounds(2);
    int ca = g_last_cid;
    CHECK(send(fb, "HELLO\n", 6, 0) == 6);
    rounds(2);
    int cb = g_last_cid;
    CHECK(ca >= 0 && cb >= 0 && ca != cb);
    CHECK(session_find("ann") == ca);

    char cmd[32];
    int n = snprintf(cmd, sizeof cmd, "KICKME %d\n", cb);
    CHECK(send(fa, cmd, (size_t)n, 0) == n);
    rounds(3);
    CHECK(g_filled_open == 1);                 /* hang doi day nhung chua bi ngat */
    CHECK(session_find("ann") == cb);
    CHECK(g_end_calls == 0);                   /* tiep quan, khong phai roi phong */

    session_logout(cb);                        /* ket thuc that: on_end dung 1 lan */
    CHECK(g_end_calls == 1);
    CHECK(g_end_lost == 0);

    int fc = connect_client(port);             /* dong socket: lost = 1 */
    CHECK(send(fc, "LOGIN cat\n", 10, 0) == 10);
    rounds(2);
    CHECK(session_find("cat") >= 0);
    close(fc);
    rounds(2);
    CHECK(session_find("cat") < 0);
    CHECK(g_end_calls == 2);
    CHECK(g_end_lost == 1);

    close(fa);
    close(fb);
    net_shutdown();
    test_rate();
    test_takeover_rate();
    test_reconnect_rate();
    printf("test_session_takeover: %d/%d PASS\n", g_checks - g_fails, g_checks);
    return g_fails ? 1 : 0;
}
