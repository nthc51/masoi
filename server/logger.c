#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "logger.h"

static FILE *g_log = NULL;

int log_open(const char *path)
{
    log_close();
    g_log = fopen(path, "a");
    return g_log ? 0 : -1;
}

void log_close(void)
{
    if (g_log) fclose(g_log);
    g_log = NULL;
}

void log_event(const char *peer, const char *user, const char *action,
               const char *fmt, ...)
{
    char detail[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(detail, sizeof detail, fmt, ap);
    va_end(ap);
    for (char *p = detail; *p; p++)
        if ((unsigned char)*p < 0x20 || *p == 0x7f) *p = '?';

    char ts[32];
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", &tm) == 0) ts[0] = '\0';

    FILE *out = g_log ? g_log : stderr;
    fprintf(out, "[%s] [%s] [%s] %s%s%s\n", ts, peer ? peer : "-", user ? user : "-",
            action, detail[0] ? " " : "", detail);
    fflush(out);
}
