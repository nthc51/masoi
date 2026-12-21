/* Server Ma soi: khoi dong + vong poll. Xu ly lenh nam o dispatch.c. */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/config.h"
#include "dispatch.h"
#include "net.h"

static volatile sig_atomic_t g_running = 1;

static void on_stop_signal(int sig)
{
    (void)sig;
    g_running = 0;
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
    install_signals();

    int lfd = net_listen(port);
    if (lfd < 0) {
        perror("net_listen");
        return 1;
    }
    net_init(lfd, dispatch_line, dispatch_too_long);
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
    return rc;
}
