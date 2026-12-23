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

static char g_taken[MAX_CLIENTS];   /* 1 = phien bi tiep quan, on_close khong goi on_end */
static session_end_fn  g_on_end;
static session_user_fn g_on_login;

/* token tinh bang mili-token (1 token = 1000): 1 ms hoi RATE_PER_SEC */
#define BUCKET_FULL (RATE_BURST * 1000LL)
typedef struct {
    long long tokens, last_ms;
    int       refusals;      /* so lan tu choi lien tiep, toi da 2 */
} Bucket;
static Bucket g_rate[MAX_CLIENTS];

/* Xo cua cac phien vua ket thuc, theo tai khoan: ket noi lai khong duoc day lai.
 * Mang vong, ghi de muc cu nhat; xo tu day sau 2 giay nen khong can nho lau. */
static struct { char user[USERNAME_MAX + 1]; Bucket b; } g_past[MAX_CLIENTS];
static int g_past_next;

static int valid_cid(int cid) { return cid >= 0 && cid < MAX_CLIENTS; }

static void rate_reset(int cid)
{
    g_rate[cid].tokens = BUCKET_FULL;
    g_rate[cid].last_ms = 0;
    g_rate[cid].refusals = 0;
}

static void rate_save(int cid, const char *user)
{
    snprintf(g_past[g_past_next].user, sizeof g_past[0].user, "%s", user);
    g_past[g_past_next].b = g_rate[cid];
    g_past_next = (g_past_next + 1) % MAX_CLIENTS;
}

/* Lay lai xo da nho cua user (va quen di: moi ten co toi da 1 muc); khong co -> day. */
static void rate_restore(int cid, const char *user)
{
    rate_reset(cid);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_past[i].user[0] == '\0' || strcasecmp(g_past[i].user, user) != 0) continue;
        g_rate[cid] = g_past[i].b;
        g_past[i].user[0] = '\0';
        return;
    }
}

int session_rate_ok(int cid, long long now_ms)
{
    if (!valid_cid(cid)) return 0;
    long long dt = now_ms - g_rate[cid].last_ms;
    if (dt > 0) {
        if (dt > BUCKET_FULL) dt = BUCKET_FULL;          /* tranh tran khi nhan */
        g_rate[cid].tokens += dt * RATE_PER_SEC;
        if (g_rate[cid].tokens > BUCKET_FULL) g_rate[cid].tokens = BUCKET_FULL;
        g_rate[cid].last_ms = now_ms;
    }
    if (g_rate[cid].tokens >= 1000) {
        g_rate[cid].tokens -= 1000;
        g_rate[cid].refusals = 0;
        return 1;
    }
    if (g_rate[cid].refusals < 2) g_rate[cid].refusals++;
    return 0;
}

int session_rate_first_refusal(int cid)
{
    return valid_cid(cid) && g_rate[cid].refusals == 1;
}

void session_init(void)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        g_user[i][0] = '\0';
        g_taken[i] = 0;
        rate_reset(i);
        g_past[i].user[0] = '\0';
    }
    g_past_next = 0;
}

void session_set_hooks(session_end_fn on_end, session_user_fn on_login)
{
    g_on_end = on_end;
    g_on_login = on_login;
}

void session_fire_login(int cid)
{
    if (g_on_login && valid_cid(cid) && g_user[cid][0] != '\0') {
        char u[USERNAME_MAX + 1];
        snprintf(u, sizeof u, "%s", g_user[cid]);
        g_on_login(cid, u);
    }
}

/* xoa phien cua cid; neu co user thi bao on_end (user copy ra truoc) */
static void end_session(int cid, int lost)
{
    if (!valid_cid(cid) || g_user[cid][0] == '\0') return;
    char u[USERNAME_MAX + 1];
    snprintf(u, sizeof u, "%s", g_user[cid]);
    g_user[cid][0] = '\0';
    rate_save(cid, u);
    if (g_on_end) g_on_end(cid, u, lost);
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
    if (valid_cid(cid)) {
        g_user[cid][0] = '\0';
        g_taken[cid] = 0;
        rate_reset(cid);
    }
    session_log(cid, "CONNECT", "%s", "");
}

void session_on_close(int cid)
{
    session_log(cid, "DISCONNECT", "%s", "");
    if (!valid_cid(cid)) return;
    if (g_taken[cid]) {   /* bi tiep quan: chi xoa phien, khong roi phong */
        g_taken[cid] = 0;
        g_user[cid][0] = '\0';
        return;
    }
    end_session(cid, 1);
}

int session_login(int cid, const char *user)
{
    if (!valid_cid(cid) || user == NULL) return -1;
    int old = session_find(user);
    if (old == cid) old = -1;
    if (old >= 0) {
        char oldname[USERNAME_MAX + 1];   /* giu ten truoc khi DROP_SLOW co the xoa phien */
        snprintf(oldname, sizeof oldname, "%.*s", USERNAME_MAX, g_user[old]);
        g_taken[old] = 1;   /* truoc khi gui: DROP_SLOW ngay luc gui van la tiep quan */
        net_sendf(old, "EVT|%s|Tai khoan vua dang nhap tu noi khac", EV_KICKED);
        const char *np = net_peer(cid);
        log_event(net_peer(old), oldname, "KICK_OLD_SESSION", "boi %s", np ? np : "-");
        /* hook on_close log DISCONNECT va xoa phien; net.c khong xu ly them
         * dong nao cua 'old' sau khi da danh dau dong */
        net_close(old);
        g_rate[cid] = g_rate[old];   /* han muc theo tai khoan, khong day lai */
        g_taken[old] = 0;
        g_user[old][0] = '\0';
    } else {
        rate_restore(cid, user);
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
    end_session(cid, 0);
}
