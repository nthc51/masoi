/* Bang phong: tao, roi, chu phong, bo vai, xin vao, moi, duoi, het han.
 * Khong net/session/logger/dong ho: moi thoi diem `now` do nguoi goi truyen vao. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "room.h"

/* Yeu cau xin vao: toi da 1 / user -> mang tinh. */
typedef struct {
    int           used;
    char          user[USERNAME_MAX + 1];
    int           room;
    long long     deadline;
    unsigned long seq;
} Req;

/* Loi moi: moi cap (phong, user) toi da 1; mang dong, giu thu tu tao. */
typedef struct {
    char          user[USERNAME_MAX + 1];
    int           room;
    long long     deadline;
    unsigned long seq;
} Inv;

static Room g_rooms[MAX_CLIENTS];
static int  g_used[MAX_CLIENTS];
static int  g_next_id;
static room_notify_fn g_notify;
static room_log_fn    g_log;
static long long      g_expire_ms;

static Req           g_req[MAX_CLIENTS];
static Inv          *g_inv;
static int           g_ninv, g_capinv;
static unsigned long g_seq;

/* Hang doi thong bao/log (xem drain). */
typedef struct {
    int  is_log;
    char user[USERNAME_MAX + 1];
    char action[24];
    char text[512];
} Out;

static Out          *g_out;
static int           g_nout, g_capout, g_draining;
static unsigned long g_dropped;       /* so muc bi bo vi het bo nho */

static void free_pending(void)
{
    free(g_inv);
    free(g_out);
    g_out = NULL;
    g_nout = g_capout = 0;
    g_inv = NULL;
    g_ninv = g_capinv = 0;
    memset(g_req, 0, sizeof g_req);
    g_seq = 0;
}

void room_init(room_notify_fn notify, room_log_fn log, long long expire_ms)
{
    free_pending();
    memset(g_rooms, 0, sizeof g_rooms);
    memset(g_used, 0, sizeof g_used);
    g_next_id = 1;
    g_notify = notify;
    g_log = log;
    g_expire_ms = expire_ms;
}

void room_free(void)
{
    free_pending();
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

/* ---- hook: thong bao/log vao hang doi, giao sau khi trang thai nhat quan ---- */
static void out_push(const Out *o)
{
    if (g_nout == g_capout) {
        int cap = g_capout ? g_capout * 2 : 32;
        Out *p = realloc(g_out, (size_t)cap * sizeof *p);
        if (p == NULL) { g_dropped++; return; }
        g_out = p;
        g_capout = cap;
    }
    g_out[g_nout++] = *o;
}

static void notify(const char *user, const char *line)
{
    Out o;
    o.is_log = 0;
    o.action[0] = '\0';
    snprintf(o.user, sizeof o.user, "%s", user);
    snprintf(o.text, sizeof o.text, "%s", line);
    out_push(&o);
}

static void rlog(const char *user, const char *action, const char *detail)
{
    Out o;
    o.is_log = 1;
    snprintf(o.user, sizeof o.user, "%s", user ? user : "-");
    snprintf(o.action, sizeof o.action, "%s", action);
    snprintf(o.text, sizeof o.text, "%s", detail ? detail : "");
    out_push(&o);
}

/* Giao het hang doi. Goi long nhau (hook goi room_*) chi them vao hang doi,
 * vong ngoai cung giao tiep theo chi so. Khong giu con tro vao hang doi qua hook. */
static void drain(void)
{
    if (g_draining) return;
    g_draining = 1;
    for (int i = 0; i < g_nout; i++) {
        Out o = g_out[i];
        if (o.is_log) { if (g_log) g_log(o.user, o.action, o.text); }
        else if (g_notify) g_notify(o.user, o.text);
    }
    g_nout = 0;
    g_draining = 0;
}

static void rlogf(const char *user, const char *action, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

static void rlogf(const char *user, const char *action, const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    rlog(user, action, buf);
}

/* Gui "EVT|<ev>|<a>|<b>" (b co the NULL). */
static void notify_evt(const char *user, const char *ev, const char *a, const char *b)
{
    char line[160];
    if (b) snprintf(line, sizeof line, "EVT|%s|%s|%s", ev, a, b);
    else   snprintf(line, sizeof line, "EVT|%s|%s", ev, a);
    notify(user, line);
}

static void notify_evt_id(const char *user, const char *ev, int id, const char *b)
{
    char num[16];
    snprintf(num, sizeof num, "%d", id);
    notify_evt(user, ev, num, b);
}

static void notify_room(const Room *r, const char *line)
{
    for (int i = 0; i < r->n; i++) notify(r->members[i], line);
}

/* ---- tra cuu ---- */
static int member_index(const Room *r, const char *user)
{
    if (user == NULL) return -1;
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

/* ---- yeu cau xin vao / loi moi: tra cuu va huy ---- */
static int find_req(const char *user)
{
    if (user == NULL) return -1;
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (g_req[i].used && strcasecmp(g_req[i].user, user) == 0) return i;
    return -1;
}

static int find_req_in(const Room *r, const char *user)
{
    int i = find_req(user);
    return (i >= 0 && g_req[i].room == r->id) ? i : -1;
}

static int find_inv(const char *user, int room)
{
    if (user == NULL) return -1;
    for (int i = 0; i < g_ninv; i++)
        if (g_inv[i].room == room && strcasecmp(g_inv[i].user, user) == 0) return i;
    return -1;
}

/* Bo yeu cau i. to_req / to_owner: ly do bao cho nguoi xin / chu phong (NULL = khong bao). */
static void drop_request(int i, const char *to_req, const char *to_owner)
{
    Req q = g_req[i];
    g_req[i].used = 0;
    if (to_req) notify_evt_id(q.user, EV_JOIN_RESULT, q.room, to_req);
    const Room *r = find_room(q.room);
    if (to_owner && r) notify_evt(r->members[0], EV_JOIN_REQ_END, q.user, to_owner);
}

/* Bo loi moi i. to_inv: bao nguoi duoc moi; to_owner: ket qua bao chu phong. */
static void drop_invite(int i, const char *to_inv, const char *to_owner)
{
    Inv q = g_inv[i];
    memmove(&g_inv[i], &g_inv[i + 1], (size_t)(g_ninv - i - 1) * sizeof g_inv[0]);
    g_ninv--;
    if (to_inv) notify_evt_id(q.user, EV_INVITE_END, q.room, to_inv);
    const Room *r = find_room(q.room);
    if (to_owner && r) notify_evt(r->members[0], EV_INVITE_RESULT, q.user, to_owner);
}

/* User khong con cho trong: huy yeu cau + moi loi moi toi user. tell_user: bao INVITE_END. */
static void cancel_user_pending(const char *user, int tell_user)
{
    int i = find_req(user);
    if (i >= 0) {
        rlogf(user, "JOIN_CANCEL", "id=%d target=%s reason=%s", g_req[i].room, user, RS_CANCELLED);
        drop_request(i, NULL, RS_CANCELLED);
    }
    for (int j = g_ninv - 1; j >= 0; j--)
        if (strcasecmp(g_inv[j].user, user) == 0) {
            rlogf(user, "INVITE_CANCEL", "id=%d target=%s reason=%s", g_inv[j].room, user,
                  RS_CANCELLED);
            drop_invite(j, tell_user ? RS_CANCELLED : NULL, RS_CANCELLED);
        }
}

/* Yeu cau cua phong, theo thu tu tao, gui cho `to` (chu phong). */
static void send_join_reqs(const Room *r, const char *to)
{
    unsigned long last = 0;
    char who[USERNAME_MAX + 1];
    for (;;) {
        int best = -1;
        for (int i = 0; i < MAX_CLIENTS; i++)
            if (g_req[i].used && g_req[i].room == r->id && g_req[i].seq > last &&
                (best < 0 || g_req[i].seq < g_req[best].seq))
                best = i;
        if (best < 0) break;
        last = g_req[best].seq;
        snprintf(who, sizeof who, "%s", g_req[best].user);
        notify_evt(to, EV_JOIN_REQ, who, NULL);
    }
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

static RoomErr impl_create(const char *user, const char *name, int *id)
{
    char clean[ROOM_NAME_MAX + 1];
    if (user == NULL) return RM_NOT_IN_ROOM;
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
    rlogf(user, "ROOM_CREATE", "id=%d name=%s", r->id, r->name);
    cancel_user_pending(user, 1);
    return RM_OK;
}

/* ---- them / bot thanh vien: moi duong vao/ra deu qua 2 ham nay ---- */
static RoomErr can_enter(const Room *r, const char *user)
{
    if (room_of(user) != 0) return RM_ALREADY_IN_ROOM;
    if (r->state != ROOM_WAITING) return RM_PLAYING;
    if (r->n >= MAX_PLAYERS) return RM_FULL;
    return RM_OK;
}

/* DUONG DUY NHAT them thanh vien (tru nguoi tao phong). */
static RoomErr enter_room(Room *r, const char *user)
{
    RoomErr e = can_enter(r, user);
    if (e != RM_OK) return e;
    char line[512];
    snprintf(line, sizeof line, "EVT|%s|%s", EV_ROOM_JOIN, user);
    notify_room(r, line);
    snprintf(r->members[r->n], sizeof r->members[0], "%s", user);
    r->n++;
    rlogf(user, "ROOM_JOIN", "id=%d", r->id);
    cancel_user_pending(user, 1);
    if (room_info_line(r->id, "EVT", line, sizeof line) > 0) notify(user, line);
    return RM_OK;
}

/* Huy moi yeu cau va loi moi cua phong (xoa phong / bat dau van). */
static void cancel_room_pending(int rid)
{
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (g_req[i].used && g_req[i].room == rid) drop_request(i, RS_CANCELLED, NULL);
    for (int j = g_ninv - 1; j >= 0; j--)
        if (g_inv[j].room == rid) drop_invite(j, RS_CANCELLED, NULL);
}

static void delete_room(Room *r, const char *last_user)
{
    int rid = r->id;
    rlogf(last_user, "ROOM_DELETE", "id=%d", rid);
    cancel_room_pending(rid);
    g_used[r - g_rooms] = 0;
    memset(r, 0, sizeof *r);
}

/* DUONG DUY NHAT bot thanh vien: chuyen chu, xoa phong neu het nguoi. */
static void remove_member(Room *r, int idx, const char *reason)
{
    char who[USERNAME_MAX + 1], line[160];
    snprintf(who, sizeof who, "%s", r->members[idx]);
    int was_owner = (idx == 0);
    int rid = r->id;

    for (int i = idx; i < r->n - 1; i++)
        memcpy(r->members[i], r->members[i + 1], sizeof r->members[i]);
    r->n--;
    rlogf(who, "ROOM_LEAVE", "id=%d reason=%s", rid, reason);
    if (r->n == 0) {
        delete_room(r, who);
        return;
    }
    snprintf(line, sizeof line, "EVT|%s|%s|%s", EV_ROOM_LEAVE, who, reason);
    notify_room(r, line);
    if (!was_owner) return;
    snprintf(line, sizeof line, "EVT|%s|%s", EV_ROOM_OWNER, r->members[0]);
    notify_room(r, line);
    rlogf(r->members[0], "ROOM_OWNER", "id=%d new=%s", rid, r->members[0]);
    send_join_reqs(r, r->members[0]);
}

static RoomErr impl_leave(const char *user)
{
    Room *r = find_room_of(user);
    if (r == NULL) return RM_NOT_IN_ROOM;
    remove_member(r, member_index(r, user), RS_LEFT);
    return RM_OK;
}

/* Kiem tra lenh chu phong: trong phong -> la chu -> WAITING. */
static RoomErr owner_check(const char *user, const char *cmd, Room **out)
{
    Room *r = find_room_of(user);
    if (r == NULL) {
        if (user) rlogf(user, "ACCESS_DENIED", "%s khong o phong nao", cmd);
        return RM_NOT_IN_ROOM;
    }
    if (strcasecmp(r->members[0], user) != 0) {
        rlogf(user, "ACCESS_DENIED", "%s khong phai chu phong", cmd);
        return RM_NOT_OWNER;
    }
    if (r->state != ROOM_WAITING) return RM_PLAYING;
    *out = r;
    return RM_OK;
}

/* ---- bo vai ---- */
static RoomErr impl_set_role(const char *user, const char *role, int on)
{
    Room *r = NULL;
    RoomErr e = owner_check(user, "ROLESET", &r);
    if (e != RM_OK) return e;
    int ro = proto_find_role(role);
    if (ro < 0) return RM_BAD_ROLE;
    on = on ? 1 : 0;
    if (r->roles[ro] == on) return RM_OK;
    r->roles[ro] = on;

    char line[96];
    const char *name = proto_role_name((SpecialRole)ro);
    snprintf(line, sizeof line, "EVT|%s|%s|%s", EV_ROLESET, name, on ? VAL_ON : VAL_OFF);
    notify_room(r, line);
    rlogf(user, "ROLESET", "id=%d %s=%s", r->id, name, on ? VAL_ON : VAL_OFF);
    return RM_OK;
}

/* ---- xin vao ---- */
static RoomErr impl_join_req(const char *user, int id, long long now)
{
    if (user == NULL) return RM_NOT_IN_ROOM;
    if (room_of(user) != 0) return RM_ALREADY_IN_ROOM;
    if (find_req(user) >= 0) return RM_REQ_PENDING;
    Room *r = find_room(id);
    if (r == NULL) return RM_NO_SUCH_ROOM;
    if (r->state != ROOM_WAITING) return RM_PLAYING;
    if (r->n >= MAX_PLAYERS) return RM_FULL;
    int slot = -1;
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (!g_req[i].used) { slot = i; break; }
    if (slot < 0) return RM_INTERNAL;
    Req *q = &g_req[slot];
    q->used = 1;
    snprintf(q->user, sizeof q->user, "%s", user);
    q->room = id;
    q->deadline = now + g_expire_ms;
    q->seq = ++g_seq;
    rlogf(user, "JOIN_REQ", "id=%d", id);
    notify_evt(r->members[0], EV_JOIN_REQ, q->user, NULL);
    return RM_OK;
}

static RoomErr impl_join_cancel(const char *user)
{
    int i = find_req(user);
    if (i < 0) return RM_NO_REQUEST;
    int rid = g_req[i].room;
    char who[USERNAME_MAX + 1];
    snprintf(who, sizeof who, "%s", g_req[i].user);
    drop_request(i, NULL, RS_CANCELLED);
    rlogf(who, "JOIN_CANCEL", "id=%d", rid);
    return RM_OK;
}

static RoomErr impl_join_accept(const char *owner, const char *target)
{
    Room *r = NULL;
    RoomErr e = owner_check(owner, "JOIN_ACCEPT", &r);
    if (e != RM_OK) return e;
    if (target == NULL) return RM_BAD_TARGET;
    int i = find_req_in(r, target);
    if (i < 0) return RM_NO_REQUEST;
    char who[USERNAME_MAX + 1];
    snprintf(who, sizeof who, "%s", g_req[i].user);
    e = can_enter(r, who);
    if (e != RM_OK) return e;                  /* vd phong day: yeu cau van con */
    drop_request(i, NULL, NULL);
    rlogf(owner, "JOIN_ACCEPT", "id=%d target=%s", r->id, who);
    return enter_room(r, who);
}

static RoomErr impl_join_reject(const char *owner, const char *target)
{
    Room *r = NULL;
    RoomErr e = owner_check(owner, "JOIN_REJECT", &r);
    if (e != RM_OK) return e;
    if (target == NULL) return RM_BAD_TARGET;
    int i = find_req_in(r, target);
    if (i < 0) return RM_NO_REQUEST;
    char who[USERNAME_MAX + 1];
    snprintf(who, sizeof who, "%s", g_req[i].user);
    drop_request(i, RS_REJECTED, NULL);
    rlogf(owner, "JOIN_REJECT", "id=%d target=%s", r->id, who);
    return RM_OK;
}

/* ---- moi ---- */
static RoomErr impl_invite(const char *owner, const char *target, long long now)
{
    Room *r = NULL;
    RoomErr e = owner_check(owner, "INVITE", &r);
    if (e != RM_OK) return e;
    if (target == NULL || strcasecmp(owner, target) == 0) return RM_BAD_TARGET;
    if (room_of(target) != 0) return RM_TARGET_IN_ROOM;
    if (find_inv(target, r->id) >= 0) return RM_ALREADY_INVITED;
    if (g_ninv == g_capinv) {
        int cap = g_capinv ? g_capinv * 2 : 16;
        Inv *p = realloc(g_inv, (size_t)cap * sizeof *p);
        if (p == NULL) return RM_INTERNAL;
        g_inv = p;
        g_capinv = cap;
    }
    Inv *q = &g_inv[g_ninv++];
    snprintf(q->user, sizeof q->user, "%s", target);
    q->room = r->id;
    q->deadline = now + g_expire_ms;
    q->seq = ++g_seq;
    rlogf(owner, "INVITE", "id=%d target=%s", r->id, q->user);

    char line[160];
    snprintf(line, sizeof line, "EVT|%s|%d|%s|%s", EV_INVITED, r->id, r->name, r->members[0]);
    notify(q->user, line);
    return RM_OK;
}

static RoomErr impl_invite_accept(const char *user, int id)
{
    int i = find_inv(user, id);
    if (i < 0) return RM_NO_INVITE;
    char who[USERNAME_MAX + 1];
    snprintf(who, sizeof who, "%s", g_inv[i].user);
    Room *r = find_room(id);
    RoomErr e = r ? can_enter(r, who) : RM_NO_INVITE;
    if (e != RM_OK) {                          /* day / dang choi: loi moi bi xoa */
        rlogf(who, "INVITE_CANCEL", "id=%d target=%s reason=%s", id, who, RS_CANCELLED);
        drop_invite(i, NULL, RS_CANCELLED);
        return e;
    }
    drop_invite(i, NULL, RS_ACCEPTED);
    rlogf(who, "INVITE_ACCEPT", "id=%d", id);
    return enter_room(r, who);
}

static RoomErr impl_invite_reject(const char *user, int id)
{
    int i = find_inv(user, id);
    if (i < 0) return RM_NO_INVITE;
    char who[USERNAME_MAX + 1];
    snprintf(who, sizeof who, "%s", g_inv[i].user);
    drop_invite(i, NULL, RS_REJECTED);
    rlogf(who, "INVITE_REJECT", "id=%d", id);
    return RM_OK;
}

/* ---- duoi ---- */
static RoomErr impl_kick(const char *owner, const char *target)
{
    Room *r = NULL;
    RoomErr e = owner_check(owner, "KICK", &r);
    if (e != RM_OK) return e;
    if (target == NULL || strcasecmp(owner, target) == 0) return RM_BAD_TARGET;
    int idx = member_index(r, target);
    if (idx < 0) return RM_NOT_MEMBER;
    char who[USERNAME_MAX + 1];
    snprintf(who, sizeof who, "%s", r->members[idx]);
    rlogf(owner, "KICK", "id=%d target=%s", r->id, who);
    notify_evt_id(who, EV_KICKED_FROM_ROOM, r->id, NULL);
    remove_member(r, idx, RS_KICKED);
    return RM_OK;
}

/* ---- nguoi dung roi di / tiep quan ---- */
static void impl_user_gone(const char *user)
{
    if (user == NULL) return;
    char who[USERNAME_MAX + 1];
    snprintf(who, sizeof who, "%s", user);      /* user co the tro vao members[] */
    Room *r = find_room_of(who);
    if (r) remove_member(r, member_index(r, who), RS_DISCONNECTED);
    cancel_user_pending(who, 0);
}

static void impl_resend(const char *user)
{
    if (user == NULL) return;
    char line[512], who[USERNAME_MAX + 1];
    const Room *r = find_room_of(user);
    if (r) {
        snprintf(who, sizeof who, "%s", user);
        if (room_info_line(r->id, "EVT", line, sizeof line) > 0) notify(who, line);
        if (strcasecmp(r->members[0], who) == 0) send_join_reqs(r, who);
    }
    for (int i = 0; i < g_ninv; i++) {
        if (strcasecmp(g_inv[i].user, user) != 0) continue;
        const Room *ir = find_room(g_inv[i].room);
        if (ir == NULL) continue;
        snprintf(line, sizeof line, "EVT|%s|%d|%s|%s", EV_INVITED, ir->id, ir->name, ir->members[0]);
        notify(g_inv[i].user, line);
    }
}

/* ---- han chot ---- */
long long room_next_deadline(void)
{
    long long best = -1;
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (g_req[i].used && (best < 0 || g_req[i].deadline < best)) best = g_req[i].deadline;
    for (int i = 0; i < g_ninv; i++)
        if (best < 0 || g_inv[i].deadline < best) best = g_inv[i].deadline;
    return best;
}

/* Muc den han som nhat (han, roi seq). is_req = 1 neu la yeu cau; -1 neu khong co. */
static int pick_due(long long now, int *is_req)
{
    int best = -1;
    long long bd = 0;
    unsigned long bs = 0;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!g_req[i].used || g_req[i].deadline > now) continue;
        if (best < 0 || g_req[i].deadline < bd ||
            (g_req[i].deadline == bd && g_req[i].seq < bs)) {
            best = i; *is_req = 1; bd = g_req[i].deadline; bs = g_req[i].seq;
        }
    }
    for (int i = 0; i < g_ninv; i++) {
        if (g_inv[i].deadline > now) continue;
        if (best < 0 || g_inv[i].deadline < bd ||
            (g_inv[i].deadline == bd && g_inv[i].seq < bs)) {
            best = i; *is_req = 0; bd = g_inv[i].deadline; bs = g_inv[i].seq;
        }
    }
    return best;
}

static void impl_expire(long long now)
{
    int is_req = 0, i;
    while ((i = pick_due(now, &is_req)) >= 0) {
        if (is_req) {
            rlogf(g_req[i].user, "JOIN_EXPIRE", "id=%d", g_req[i].room);
            drop_request(i, RS_EXPIRED, RS_EXPIRED);
        } else {
            rlogf(g_inv[i].user, "INVITE_EXPIRE", "id=%d", g_inv[i].room);
            drop_invite(i, RS_EXPIRED, RS_EXPIRED);
        }
    }
}

/* ---- dong thong tin phong ---- */
int room_info_line(int id, const char *prefix, char *out, size_t outsz)
{
    const Room *r = find_room(id);
    if (r == NULL || prefix == NULL || out == NULL || outsz == 0) return -1;
    char mem[MAX_PLAYERS * (USERNAME_MAX + 1) + 1], roles[160];
    size_t m = 0, k = 0;
    mem[0] = roles[0] = '\0';
    for (int i = 0; i < r->n; i++)
        m += (size_t)snprintf(mem + m, sizeof mem - m, "%s%s", i ? "," : "", r->members[i]);
    for (int i = 0; i < ROLE__COUNT; i++)
        if (r->roles[i])
            k += (size_t)snprintf(roles + k, sizeof roles - k, "%s%s", k ? "," : "",
                                  proto_role_name((SpecialRole)i));
    int len = snprintf(out, outsz, "%s|%s|%d|%s|%s|%s|%d/%d|%s|%s", prefix, EV_ROOM_INFO,
                       r->id, r->name, r->members[0],
                       r->state == ROOM_WAITING ? "WAITING" : "PLAYING",
                       r->n, MAX_PLAYERS, mem, k ? roles : "-");
    return (len < 0 || (size_t)len >= outsz) ? -1 : len;
}

/* ---- API cong khai: doi trang thai xong moi giao thong bao ---- */
void room_set_state(int id, RoomState s)
{
    Room *r = find_room(id);
    if (r == NULL) return;
    r->state = s;
    if (s == ROOM_PLAYING) cancel_room_pending(id);
    drain();
}

RoomErr room_create(const char *u, const char *name, int *id)
{ RoomErr e = impl_create(u, name, id); drain(); return e; }
RoomErr room_leave(const char *u)
{ RoomErr e = impl_leave(u); drain(); return e; }
RoomErr room_set_role(const char *u, const char *role, int on)
{ RoomErr e = impl_set_role(u, role, on); drain(); return e; }
RoomErr room_join_req(const char *u, int id, long long now)
{ RoomErr e = impl_join_req(u, id, now); drain(); return e; }
RoomErr room_join_cancel(const char *u)
{ RoomErr e = impl_join_cancel(u); drain(); return e; }
RoomErr room_join_accept(const char *o, const char *t)
{ RoomErr e = impl_join_accept(o, t); drain(); return e; }
RoomErr room_join_reject(const char *o, const char *t)
{ RoomErr e = impl_join_reject(o, t); drain(); return e; }
RoomErr room_invite(const char *o, const char *t, long long now)
{ RoomErr e = impl_invite(o, t, now); drain(); return e; }
RoomErr room_invite_accept(const char *u, int id)
{ RoomErr e = impl_invite_accept(u, id); drain(); return e; }
RoomErr room_invite_reject(const char *u, int id)
{ RoomErr e = impl_invite_reject(u, id); drain(); return e; }
RoomErr room_kick(const char *o, const char *t)
{ RoomErr e = impl_kick(o, t); drain(); return e; }
RoomErr room_owner_check(const char *user, const char *cmd)
{ Room *r = NULL; RoomErr e = owner_check(user, cmd, &r); drain(); return e; }
void room_user_gone(const char *u) { impl_user_gone(u); drain(); }
void room_resend(const char *u)    { impl_resend(u); drain(); }
void room_expire(long long now)    { impl_expire(now); drain(); }
