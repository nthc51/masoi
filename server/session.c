/* Bang phien theo cid (dac ta muc 3). Danh tinh luon lay tu day,
 * khong bao gio tu truong client gui len. */
#include "session.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "logger.h"
#include "net.h"

static char g_user[MAX_CLIENTS][USERNAME_MAX + 1];   /* "" = chua dang nhap */

static int valid_cid(int cid) { return cid >= 0 && cid < MAX_CLIENTS; }

void session_init(void)
{
    for (int i = 0; i < MAX_CLIENTS; i++) g_user[i][0] = '\0';
}

const char *session_user(int cid)
{
    if (!valid_cid(cid) || g_user[cid][0] == '\0') return NULL;
    return g_user[cid];
}

int session_find(const char *user)
{
    if (user == NULL) return -1;
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (g_user[i][0] != '\0' && strcasecmp(g_user[i], user) == 0) return i;
    return -1;
}

void session_log(int cid, const char *action, const char *fmt, ...)
{
    char detail[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(detail, sizeof detail, fmt, ap);
    va_end(ap);
    log_event(net_peer(cid), session_user(cid), action, "%s", detail);
}

void session_on_open(int cid)
{
    if (valid_cid(cid)) g_user[cid][0] = '\0';
    session_log(cid, "CONNECT", "%s", "");
}

void session_on_close(int cid)
{
    session_log(cid, "DISCONNECT", "%s", "");
    if (valid_cid(cid)) g_user[cid][0] = '\0';
}

int session_login(int cid, const char *user)
{
    if (!valid_cid(cid) || user == NULL) return -1;
    int old = session_find(user);
    if (old == cid) old = -1;
    if (old >= 0) {
        char oldname[USERNAME_MAX + 1];   /* giu ten truoc khi DROP_SLOW co the xoa phien */
        snprintf(oldname, sizeof oldname, "%s", g_user[old]);
        net_sendf(old, "EVT|%s|Tai khoan vua dang nhap tu noi khac", EV_KICKED);
        const char *np = net_peer(cid);
        log_event(net_peer(old), oldname, "KICK_OLD_SESSION", "boi %s", np ? np : "-");
        /* hook on_close log DISCONNECT va xoa phien; net.c khong xu ly them
         * dong nao cua 'old' sau khi da danh dau dong */
        net_close(old);
        g_user[old][0] = '\0';
    }
    snprintf(g_user[cid], sizeof g_user[cid], "%s", user);
    return old;
}

static int cmp_names(const void *a, const void *b)
{
    return strcasecmp(*(const char *const *)a, *(const char *const *)b);
}

int session_online(const char **names, int max)
{
    int n = 0;
    for (int i = 0; i < MAX_CLIENTS && n < max; i++)
        if (g_user[i][0] != '\0') names[n++] = g_user[i];
    qsort(names, (size_t)n, sizeof names[0], cmp_names);
    return n;
}

void session_logout(int cid)
{
    if (valid_cid(cid)) g_user[cid][0] = '\0';
}
