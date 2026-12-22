/* Server Ma soi: khoi dong + vong poll. Xu ly lenh nam o dispatch.c. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../common/config.h"
#include "../common/util.h"
#include "account.h"
#include "dispatch.h"
#include "game_flow.h"
#include "gamelog.h"
#include "logger.h"
#include "net.h"
#include "room.h"
#include "room_cmd.h"
#include "session.h"
#include "timer.h"

static volatile sig_atomic_t g_running = 1;
static int g_wake[2] = { -1, -1 };   /* self-pipe: signal -> danh thuc poll */

static void on_stop_signal(int sig)
{
    (void)sig;
    int e = errno;
    g_running = 0;
    if (g_wake[1] >= 0) {
        ssize_t r = write(g_wake[1], "x", 1);   /* async-signal-safe; day thi bo qua */
        (void)r;
    }
    errno = e;
}

static int open_wake_pipe(void)
{
    if (pipe(g_wake) < 0) return -1;
    for (int i = 0; i < 2; i++) {
        int fl = fcntl(g_wake[i], F_GETFL);
        if (fl < 0 || fcntl(g_wake[i], F_SETFL, fl | O_NONBLOCK) < 0) return -1;
    }
    return 0;
}

static void close_wake_pipe(void)
{
    /* bo qua tin hieu dung truoc: handler khong duoc ghi vao fd da dong/dung lai */
    signal(SIGINT, SIG_IGN);
    signal(SIGTERM, SIG_IGN);
    for (int i = 0; i < 2; i++) {
        if (g_wake[i] >= 0) close(g_wake[i]);
        g_wake[i] = -1;
    }
}

static int parse_port(const char *s)
{
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < 1 || v > 65535) return -1;
    return (int)v;
}

static void install_signals(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_stop_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;   /* khong SA_RESTART: poll tra EINTR */
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    signal(SIGPIPE, SIG_IGN);
}

static int make_dir(const char *path)
{
    if (mkdir(path, 0755) < 0 && errno != EEXIST) {
        fprintf(stderr, "mkdir %s: %s\n", path, strerror(errno));
        return -1;
    }
    return 0;
}

/* Nap accounts.txt. File co nhung doc loi -> tu choi khoi dong (tranh ghi de).
 * Log ACCOUNTS_LOADED de sau SERVER_START (dong log dau luon la SERVER_START). */
static int load_accounts(int *n, int *bad)
{
    *bad = 0;
    *n = acc_init(ACCOUNTS_FILE, util_scaled_ms(T_LOGIN_LOCK), bad);
    if (*n < 0) {
        log_event(NULL, NULL, "ACCOUNTS_ERROR", "khong doc duoc %s", ACCOUNTS_FILE);
        fprintf(stderr, "khong doc duoc %s, dung server\n", ACCOUNTS_FILE);
        acc_free();
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    int port = PORT, nacc = 0, nbad = 0;
    if (argc > 2) {
        fprintf(stderr, "usage: %s [port]\n", argv[0]);
        return 2;
    }
    if (argc == 2 && (port = parse_port(argv[1])) < 0) {
        fprintf(stderr, "invalid port: %s (1..65535)\n", argv[1]);
        return 2;
    }
    if (make_dir(DATA_DIR) < 0 || make_dir(LOG_DIR) < 0) return 1;
    if (log_open(SERVER_LOG) < 0)
        fprintf(stderr, "khong mo duoc %s, log ghi ra stderr\n", SERVER_LOG);
    if (load_accounts(&nacc, &nbad) < 0) {
        log_close();
        return 1;
    }
    session_init();
    room_cmd_init();
    flow_init();
    if (open_wake_pipe() < 0) {
        perror("pipe");
        close_wake_pipe();
        acc_free();
        log_close();
        return 1;
    }
    install_signals();

    int lfd = net_listen(port);
    if (lfd < 0) {
        perror("net_listen");
        close_wake_pipe();
        acc_free();
        log_close();
        return 1;
    }
    net_init(lfd, dispatch_line, dispatch_too_long);
    net_set_wakeup_fd(g_wake[0]);
    net_set_hooks(session_on_open, session_on_close);
    log_event(NULL, NULL, "SERVER_START", "port=%d", port);
    log_event(NULL, NULL, "ACCOUNTS_LOADED", "n=%d bad=%d", nacc, nbad);
    if (gamelog_init() != 0)   /* van van choi duoc, chi khong co log van */
        log_event(NULL, NULL, "ERROR", "khong mo duoc thu muc %s", GAMES_DIR);
    printf("listening on %d\n", port);
    fflush(stdout);

    int rc = 0;
    while (g_running) {
        room_cmd_rearm();   /* lenh/su kien vong truoc co the doi han */
        int tmo = timer_poll_timeout(util_now_ms());
        if (net_poll_once(tmo) < 0) {
            perror("poll");
            rc = 1;
            break;
        }
        timer_run(util_now_ms());
    }
    flow_free();      /* truoc net_shutdown: dong ket noi khong duoc tinh la roi van */
    net_shutdown();
    room_free();
    timer_free();
    close_wake_pipe();
    acc_free();
    log_event(NULL, NULL, "SERVER_STOP", "%s", "");
    log_close();
    return rc;
}
