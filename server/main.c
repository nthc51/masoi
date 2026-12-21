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
#include "dispatch.h"
#include "logger.h"
#include "net.h"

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

/* Tam thoi (Task 3 chuyen sang session.c): log ket noi/ngat */
static void on_conn_open(int cid)
{
    log_event(net_peer(cid), NULL, "CONNECT", "%s", "");
}

static void on_conn_close(int cid)
{
    log_event(net_peer(cid), NULL, "DISCONNECT", "%s", "");
}

static int make_dir(const char *path)
{
    if (mkdir(path, 0755) < 0 && errno != EEXIST) {
        fprintf(stderr, "mkdir %s: %s\n", path, strerror(errno));
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    int port = PORT;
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
    if (open_wake_pipe() < 0) {
        perror("pipe");
        close_wake_pipe();
        log_close();
        return 1;
    }
    install_signals();

    int lfd = net_listen(port);
    if (lfd < 0) {
        perror("net_listen");
        close_wake_pipe();
        log_close();
        return 1;
    }
    net_init(lfd, dispatch_line, dispatch_too_long);
    net_set_wakeup_fd(g_wake[0]);
    net_set_hooks(on_conn_open, on_conn_close);
    log_event(NULL, NULL, "SERVER_START", "port=%d", port);
    printf("listening on %d\n", port);
    fflush(stdout);

    int rc = 0;
    while (g_running) {
        if (net_poll_once(-1) < 0) {
            perror("poll");
            rc = 1;
            break;
        }
    }
    net_shutdown();
    close_wake_pipe();
    log_event(NULL, NULL, "SERVER_STOP", "%s", "");
    log_close();
    return rc;
}
