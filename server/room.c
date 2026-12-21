/* Bang phong: tao, roi, chu phong, bo vai, liet ke. Khong net/session/logger/dong ho. */
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "room.h"

static Room g_rooms[MAX_CLIENTS];
static int  g_used[MAX_CLIENTS];
static int  g_next_id;
static room_notify_fn g_notify;
static room_log_fn    g_log;
static long long      g_expire_ms;

void room_init(room_notify_fn notify, room_log_fn log, long long expire_ms)
{
    memset(g_rooms, 0, sizeof g_rooms);
    memset(g_used, 0, sizeof g_used);
    g_next_id = 1;
    g_notify = notify;
    g_log = log;
    g_expire_ms = expire_ms;
}

void room_free(void)
{
    memset(g_rooms, 0, sizeof g_rooms);
    memset(g_used, 0, sizeof g_used);
    g_notify = NULL;
    g_log = NULL;
}

const char *room_err_code(RoomErr e)
{
    switch (e) {
    case RM_OK:              return "OK";
    case RM_NOT_IN_ROOM:     return E_NOT_IN_ROOM;
    case RM_ALREADY_IN_ROOM: return E_ALREADY_IN_ROOM;
    case RM_NO_SUCH_ROOM:    return E_NO_SUCH_ROOM;
    case RM_FULL:            return E_ROOM_FULL;
    case RM_PLAYING:         return E_ROOM_PLAYING;
    case RM_NOT_OWNER:       return E_NOT_OWNER;
    case RM_BAD_NAME:        return E_BAD_ROOM_NAME;
    case RM_REQ_PENDING:     return E_REQUEST_PENDING;
    case RM_NO_REQUEST:      return E_NO_REQUEST;
    case RM_NO_INVITE:       return E_NO_INVITE;
    case RM_ALREADY_INVITED: return E_ALREADY_INVITED;
    case RM_TARGET_IN_ROOM:  return E_TARGET_IN_ROOM;
    case RM_NOT_MEMBER:      return E_NOT_IN_THIS_ROOM;
    case RM_BAD_TARGET:      return E_BAD_TARGET;
    case RM_BAD_ROLE:        return E_BAD_ROLE;
    case RM_INTERNAL:        return E_INTERNAL;
    }
    return E_INTERNAL;
}

/* ---- hook ---- */
static void notify(const char *user, const char *line)
{
    if (g_notify) g_notify(user, line);
}

static void rlog(const char *user, const char *action, const char *detail)
{
    if (g_log) g_log(user, action, detail);
}

static void notify_room(const Room *r, const char *line)
{
    for (int i = 0; i < r->n; i++) notify(r->members[i], line);
}

/* ---- tra cuu ---- */
static int member_index(const Room *r, const char *user)
{
    for (int i = 0; i < r->n; i++)
        if (strcasecmp(r->members[i], user) == 0) return i;
    return -1;
}

static Room *find_room_of(const char *user)
{
    if (user == NULL) return NULL;
    for (int s = 0; s < MAX_CLIENTS; s++)
        if (g_used[s] && member_index(&g_rooms[s], user) >= 0) return &g_rooms[s];
    return NULL;
}

int room_of(const char *user)
{
    const Room *r = find_room_of(user);
    return r ? r->id : 0;
}

static Room *find_room(int id)
{
    for (int s = 0; s < MAX_CLIENTS; s++)
        if (g_used[s] && g_rooms[s].id == id) return &g_rooms[s];
    return NULL;
}

const Room *room_get(int id)
{
    return find_room(id);
}

int room_list(int *ids, int max)
{
    int k = 0;
    /* id tang theo thu tu tao nhung slot co the dung lai -> chon id nho nhat con lai */
    int last = 0;
    while (k < max) {
        int best = 0;
        for (int s = 0; s < MAX_CLIENTS; s++)
            if (g_used[s] && g_rooms[s].id > last && (best == 0 || g_rooms[s].id < best))
                best = g_rooms[s].id;
        if (best == 0) break;
        ids[k++] = best;
        last = best;
    }
    return k;
}

void room_set_state(int id, RoomState s)
{
    Room *r = find_room(id);
    if (r) r->state = s;
}

/* ---- tao phong ---- */
/* Bo dau cach hai dau; hop le: 1..ROOM_NAME_MAX byte, khong '|', khong byte dieu khien. */
static int clean_name(const char *in, char *out)
{
    if (in == NULL) return 0;
    while (*in == ' ') in++;
    size_t len = strlen(in);
    while (len > 0 && in[len - 1] == ' ') len--;
    if (len == 0 || len > ROOM_NAME_MAX) return 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '|' || c < 0x20 || c == 0x7F) return 0;
    }
    memcpy(out, in, len);
    out[len] = '\0';
    return 1;
}

static void log_fmt(const char *user, const char *action, const char *fmt, int id, const char *s)
{
    char buf[128];
    snprintf(buf, sizeof buf, fmt, id, s ? s : "");
    rlog(user, action, buf);
}

RoomErr room_create(const char *user, const char *name, int *id)
{
    char clean[ROOM_NAME_MAX + 1];
    if (room_of(user) != 0) return RM_ALREADY_IN_ROOM;
    if (!clean_name(name, clean)) return RM_BAD_NAME;
    int slot = -1;
    for (int s = 0; s < MAX_CLIENTS; s++)
        if (!g_used[s]) { slot = s; break; }
    if (slot < 0) return RM_INTERNAL;

    Room *r = &g_rooms[slot];
    memset(r, 0, sizeof *r);
    r->id = g_next_id++;
    snprintf(r->name, sizeof r->name, "%s", clean);
    r->state = ROOM_WAITING;
    r->n = 1;
    snprintf(r->members[0], sizeof r->members[0], "%s", user);
    for (int i = 0; i < ROLE__COUNT; i++) r->roles[i] = 1;
    g_used[slot] = 1;
    if (id) *id = r->id;
    log_fmt(user, "ROOM_CREATE", "id=%d name=%s", r->id, r->name);
    return RM_OK;
}

/* ---- roi phong ---- */
RoomErr room_leave(const char *user)
{
    Room *r = find_room_of(user);
    if (r == NULL) return RM_NOT_IN_ROOM;
    int idx = member_index(r, user);
    char who[USERNAME_MAX + 1], line[128];
    snprintf(who, sizeof who, "%s", r->members[idx]);
    int was_owner = (idx == 0);
    int rid = r->id;

    for (int i = idx; i < r->n - 1; i++)
        memcpy(r->members[i], r->members[i + 1], sizeof r->members[i]);
    r->n--;
    log_fmt(who, "ROOM_LEAVE", "id=%d%s", rid, "");
    if (r->n == 0) {
        log_fmt(who, "ROOM_DELETE", "id=%d%s", rid, "");
        g_used[r - g_rooms] = 0;
        memset(r, 0, sizeof *r);
        return RM_OK;
    }
    snprintf(line, sizeof line, "EVT|%s|%s|%s", EV_ROOM_LEAVE, who, RS_LEFT);
    notify_room(r, line);
    if (was_owner) {
        snprintf(line, sizeof line, "EVT|%s|%s", EV_ROOM_OWNER, r->members[0]);
        notify_room(r, line);
        log_fmt(r->members[0], "ROOM_OWNER", "id=%d new=%s", rid, r->members[0]);
    }
    return RM_OK;
}

/* ---- bo vai ---- */
RoomErr room_set_role(const char *user, const char *role, int on)
{
    Room *r = find_room_of(user);
    if (r == NULL) return RM_NOT_IN_ROOM;
    if (strcasecmp(r->members[0], user) != 0) {
        rlog(user, "ACCESS_DENIED", "ROLESET khong phai chu phong");
        return RM_NOT_OWNER;
    }
    if (r->state != ROOM_WAITING) return RM_PLAYING;
    int ro = proto_find_role(role);
    if (ro < 0) return RM_BAD_ROLE;
    on = on ? 1 : 0;
    if (r->roles[ro] == on) return RM_OK;
    r->roles[ro] = on;

    char line[96], buf[96];
    const char *name = proto_role_name((SpecialRole)ro);
    snprintf(line, sizeof line, "EVT|%s|%s|%s", EV_ROLESET, name, on ? VAL_ON : VAL_OFF);
    notify_room(r, line);
    snprintf(buf, sizeof buf, "id=%d %s=%s", r->id, name, on ? VAL_ON : VAL_OFF);
    rlog(user, "ROLESET", buf);
    return RM_OK;
}
