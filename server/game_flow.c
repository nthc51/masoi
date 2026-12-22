/* Luong van: bat dau, pha theo gio, doi GameReport thanh EVT, roi van, ket thuc, diem.
 * Thu tu dong khi 1 pha ket thuc: NOMINATE_RESULT/FINAL_RESULT -> DEATH -> HUNTER_TURN
 * -> WITCH_INFO (rieng) -> PHASE -> (ENDED) GAME_END + GAME_RESULT + file log
 * -> ROOM_LEAVE cua nguoi dang mat ket noi -> ROOM_INFO.
 * Log van: moi buoc ghi tron ven TRUOC khi gui, vi lan gui co the long flow_quit. */
#include "game_flow.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../common/util.h"
#include "account.h"
#include "flow_log.h"
#include "gamelog.h"
#include "logger.h"
#include "net.h"
#include "room.h"
#include "session.h"
#include "timer.h"

#define MAX_GAMES (MAX_CLIENTS / MIN_PLAYERS)
#define NAMES_LEN (MAX_PLAYERS * (USERNAME_MAX + 1) + 1)

typedef struct { int idx, night; char *line; } Priv;   /* dong rieng da gui, cho RESYNC */

typedef struct Flow Flow;
typedef struct {
    Flow     *f;
    int       idx;
    int       timer;       /* han giu cho; 0 = khong giu cho */
    int       told_off;    /* 1 = nguoi khac da nhan PLAYER_DC, chua nhan PLAYER_BACK */
    int       notice;      /* hen gio gui PLAYER_DC bi hoan; 0 = khong co */
    long long full_at;     /* luc han muc bao rot day lai, ms don dieu; da qua = dang day */
} Hold;

struct Flow {
    int       used, room_id, game_id;
    Game      g;
    GameLog   log;
    int       last_vote[MAX_PLAYERS];  /* phieu can da ghi log dem nay, -1 */
    int       timer;              /* hen gio pha; 0 = khong co */
    long long phase_end;          /* han cua pha, ms don dieu */
    int       end_timer;          /* ket thuc hoan lai sau flow_quit; 0 = khong co */
    int       left[MAX_PLAYERS];  /* 1 = da roi van (khong nhan tin nua) */
    Priv     *priv;
    int       npriv, cappriv;
    Hold      hold[MAX_PLAYERS];  /* moi ghe: giu cho va thong bao mat ket noi */
};

static Flow g_flows[MAX_GAMES];
static int  g_quitting;           /* dang trong flow_quit: hoan phan ket thuc van */

static void enter_phase(Flow *f);

/* ---- tien ich ---- */
static void flog(const char *user, const char *action, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

static void flog(const char *user, const char *action, const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    int cid = user ? session_find(user) : -1;
    log_event(cid >= 0 ? net_peer(cid) : NULL, user, action, "%s", buf);
}

static Flow *find_room_flow(int room_id)
{
    for (int i = 0; i < MAX_GAMES; i++)
        if (g_flows[i].used && g_flows[i].room_id == room_id) return &g_flows[i];
    return NULL;
}

static const char *pname(const Flow *f, int i) { return f->g.p[i].name; }

/* Nguoi choi i con trong phong: chua roi van va van la thanh vien phong. */
static int player_here(const Flow *f, int i)
{
    return !f->left[i] && room_of(pname(f, i)) == f->room_id;
}

static void send_to(const Flow *f, int i, const char *line)
{
    if (!player_here(f, i)) return;
    int cid = session_find(pname(f, i));
    if (cid >= 0) net_send_line(cid, line);
}

static void send_all(const Flow *f, const char *line)
{
    for (int i = 0; i < f->g.n; i++) send_to(f, i, line);
}

static void keep_private(Flow *f, int idx, const char *line)
{
    if (f->npriv == f->cappriv) {
        int cap = f->cappriv ? f->cappriv * 2 : 8;
        Priv *p = realloc(f->priv, (size_t)cap * sizeof *p);
        if (p == NULL) return;
        f->priv = p;
        f->cappriv = cap;
    }
    size_t len = strlen(line) + 1;
    char *copy = malloc(len);
    if (copy == NULL) return;
    memcpy(copy, line, len);
    f->priv[f->npriv].idx = idx;
    f->priv[f->npriv].night = f->g.day;
    f->priv[f->npriv].line = copy;
    f->npriv++;
}

static void cancel_hold(Flow *f, int i)
{
    timer_cancel(f->hold[i].timer);
    f->hold[i].timer = 0;
}

static void cancel_notice(Flow *f, int i)
{
    timer_cancel(f->hold[i].notice);
    f->hold[i].notice = 0;
}

static void free_flow(Flow *f)
{
    for (int i = 0; i < MAX_PLAYERS; i++) {
        cancel_hold(f, i);
        cancel_notice(f, i);
    }
    timer_cancel(f->timer);
    timer_cancel(f->end_timer);
    for (int i = 0; i < f->npriv; i++) free(f->priv[i].line);
    free(f->priv);
    gamelog_close(&f->log);
    memset(f, 0, sizeof *f);
}

/* "a,b,c" theo thu tu ghe */
static void join_names(const Flow *f, const int idx[], int k, char *out, size_t outsz)
{
    size_t m = 0;
    out[0] = '\0';
    for (int i = 0; i < k && m < outsz; i++)
        m += (size_t)snprintf(out + m, outsz - m, "%s%s", i ? "," : "", pname(f, idx[i]));
}

static int phase_seconds(GamePhase p)
{
    switch (p) {
    case PHASE_ROLE_REVEAL:  return T_ROLE_REVEAL;
    case PHASE_NIGHT:        return T_NIGHT;
    case PHASE_WITCH:        return T_WITCH;
    case PHASE_DAY_ANNOUNCE: return T_DAY_ANNOUNCE;
    case PHASE_HUNTER:       return T_HUNTER;
    case PHASE_DISCUSS:      return T_DISCUSS;
    case PHASE_NOMINATE:     return T_NOMINATE;
    case PHASE_DEFENSE:      return T_DEFENSE;
    case PHASE_FINAL_VOTE:   return T_FINAL_VOTE;
    default:                 return 0;
    }
}

/* ---- API gui ---- */
void flow_send_players(int room_id, const char *line)
{
    Flow *f = find_room_flow(room_id);
    if (f) send_all(f, line);
}

void flow_send_private(int room_id, int idx, const char *line, int keep)
{
    Flow *f = find_room_flow(room_id);
    if (f == NULL || idx < 0 || idx >= f->g.n) return;
    send_to(f, idx, line);
    if (keep) keep_private(f, idx, line);
}

/* ---- ghi log van ---- */
void flow_note(int room_id, const char *fmt, ...)
{
    Flow *f = find_room_flow(room_id);
    if (f == NULL) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    gamelog_line(&f->log, "%s", buf);
}

void flow_note_vote(int room_id, const char *fmt, ...)
{
    Flow *f = find_room_flow(room_id);
    if (f == NULL) return;
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    gamelog_vote(&f->log, "%s", buf);
}

static void reset_votes(Flow *f)
{
    for (int i = 0; i < MAX_PLAYERS; i++) f->last_vote[i] = -1;
}

int flow_vote_changed(int room_id, int idx, int target)
{
    Flow *f = find_room_flow(room_id);
    if (f == NULL || idx < 0 || idx >= f->g.n || f->last_vote[idx] == target) return 0;
    f->last_vote[idx] = target;
    return 1;
}

/* Mo file log va ghi phan dau; loi -> van van chay, khong co log. */
static void open_log(Flow *f, const Room *r)
{
    const char *peers[MAX_PLAYERS];
    if (gamelog_open(&f->log) != 0)
        flog(NULL, "ERROR", "khong mo duoc log van %d", f->log.id);
    f->game_id = f->log.id;
    for (int i = 0; i < f->g.n; i++) peers[i] = net_peer(session_find(pname(f, i)));
    flow_log_start(&f->log, &f->g, f->room_id, r->roles, peers);
    reset_votes(f);
}

/* Dong file log; 1 neu file day du va gui duoc. */
static int close_log(Flow *f)
{
    if (f->log.fp == NULL) return 0;         /* da bao ERROR luc mo */
    if (gamelog_close(&f->log) == 0) return 1;
    flog(NULL, "ERROR", "loi ghi log van %d", f->game_id);
    return 0;
}

/* Gui file log cho nguoi con trong phong (ke ca da chet). Moi nguoi 3 phan lien nhau;
 * phan nao loi thi ket noi do da bi dong. */
static void send_log(const Flow *f)
{
    char name[32], *data;
    size_t len;
    int cids[MAX_PLAYERS], k = 0;
    if (gamelog_load(f->game_id, &data, &len) != 0) {
        flog(NULL, "ERROR", "khong doc duoc log van %d", f->game_id);
        return;
    }
    if (len > GAMELOG_SEND_MAX) {      /* gui se tran hang doi va ngat moi nguoi */
        flog(NULL, "ERROR", "log van %d qua dai (%zu byte), khong gui", f->game_id, len);
        free(data);
        return;
    }
    gamelog_name(f->game_id, name, sizeof name);
    for (int i = 0; i < f->g.n; i++) {
        int cid = player_here(f, i) ? session_find(pname(f, i)) : -1;
        if (cid >= 0) cids[k++] = cid;
    }
    for (int i = 0; i < k; i++)
        if (net_sendf(cids[i], "EVT|%s|%s|%zu", EV_FILE_BEGIN, name, len) == 0 &&
            net_send_raw(cids[i], data, len) == 0)
            net_sendf(cids[i], "EVT|%s|%s", EV_FILE_END, name);
    free(data);
}

/* ---- doi GameReport thanh EVT ---- */
static void emit_nominate_result(const Flow *f, const GameReport *rep)
{
    char list[MAX_LINE], line[MAX_LINE];
    size_t m = 0;
    list[0] = '\0';
    for (int i = 0; i < f->g.n && m < sizeof list; i++) {
        int t = rep->votes[i];
        if (t == -2) continue;                       /* khong bau */
        m += (size_t)snprintf(list + m, sizeof list - m, "%s%s:%s", m ? "," : "",
                              pname(f, i), t >= 0 ? pname(f, t) : "-");
    }
    snprintf(line, sizeof line, "EVT|%s|%s|%s", EV_NOMINATE_RESULT,
             rep->nominee >= 0 ? pname(f, rep->nominee) : "-", list);
    send_all(f, line);
}

static void emit_final_result(const Flow *f, const GameReport *rep, int nominee)
{
    char list[MAX_LINE], line[MAX_LINE];
    size_t m = 0;
    list[0] = '\0';
    for (int i = 0; i < f->g.n && m < sizeof list; i++) {
        int fv = rep->votes[i];
        if (fv != FV_HANG && fv != FV_SPARE) continue;
        m += (size_t)snprintf(list + m, sizeof list - m, "%s%s:%s", m ? "," : "",
                              pname(f, i), fv == FV_HANG ? FINAL_HANG : FINAL_SPARE);
    }
    snprintf(line, sizeof line, "EVT|%s|%s|%d|%d|%s|%s", EV_FINAL_RESULT,
             nominee >= 0 ? pname(f, nominee) : "-", rep->hang, rep->spare,
             rep->hanged >= 0 ? VERDICT_HANGED : VERDICT_SPARED, list);
    send_all(f, line);
}

static const char *cause_name(DeathCause c)
{
    switch (c) {
    case DC_HANGED: return CAUSE_HANGED;
    case DC_SHOT:   return CAUSE_SHOT;
    case DC_QUIT:   return CAUSE_QUIT;
    default:        return CAUSE_NIGHT;   /* bi can / bi doc: khong noi ro */
    }
}

static void emit_deaths(const Flow *f, const GameReport *rep)
{
    char line[160];
    for (int k = 0; k < rep->ndeaths; k++) {
        int i = rep->deaths[k].idx;
        snprintf(line, sizeof line, "EVT|%s|%s|%s|%s", EV_DEATH, pname(f, i),
                 game_role_name(f->g.p[i].role), cause_name(rep->deaths[k].cause));
        send_all(f, line);
    }
}

static void emit_witch_info(Flow *f, const GameReport *rep)
{
    char line[160];
    int s = 0, p = 0;
    game_witch_potions(&f->g, &s, &p);
    snprintf(line, sizeof line, "EVT|%s|%s|%d|%d", EV_WITCH_INFO,
             rep->bite >= 0 ? pname(f, rep->bite) : "-", s, p);
    for (int i = 0; i < f->g.n; i++)
        if (f->g.p[i].alive && f->g.p[i].role == ROLE_WITCH) {
            send_to(f, i, line);
            keep_private(f, i, line);
        }
}

/* Cac dong cua 1 lan game_advance, truoc PHASE cua pha moi. */
static void emit_report(Flow *f, const GameReport *rep, int nominee_before)
{
    char line[160];
    if (rep->from == PHASE_NOMINATE) emit_nominate_result(f, rep);
    if (rep->from == PHASE_FINAL_VOTE) emit_final_result(f, rep, nominee_before);
    emit_deaths(f, rep);
    if (rep->to == PHASE_HUNTER && game_pending_hunter(&f->g) >= 0) {
        snprintf(line, sizeof line, "EVT|%s|%s", EV_HUNTER_TURN,
                 pname(f, game_pending_hunter(&f->g)));
        send_all(f, line);
    }
    if (rep->to == PHASE_WITCH) emit_witch_info(f, rep);
}

/* ---- ket thuc van ---- */
static const char *winner_name(Winner w)
{
    switch (w) {
    case WIN_WOLVES: return WINNER_WOLVES;
    case WIN_IDIOT:  return WINNER_IDIOT;
    default:         return WINNER_VILLAGE;
    }
}

/* Them van vao chi muc lich su (ca nguoi da roi); loi khong anh huong van. */
static void add_history(const Flow *f, const int won[], const int olds[], const int news[])
{
    GameHistRow rows[MAX_PLAYERS];
    for (int i = 0; i < f->g.n; i++) {
        rows[i].name = pname(f, i);
        rows[i].role = game_role_name(f->g.p[i].role);
        rows[i].won = won[i];
        rows[i].delta = news[i] - olds[i];
    }
    if (gamelog_index_add(f->game_id, winner_name(f->g.winner), rows, f->g.n) != 0)
        flog(NULL, "ERROR", "khong ghi duoc lich su van %d", f->game_id);
}

/* Tinh diem moi nguoi (ca nguoi da roi), ghi file 1 lan, ghi va dong log van, roi gui
 * GAME_END + GAME_RESULT + file log. */
static void score_and_announce(Flow *f)
{
    const char *names[MAX_PLAYERS];
    int won[MAX_PLAYERS], olds[MAX_PLAYERS], news[MAX_PLAYERS];
    char line[256];
    for (int i = 0; i < f->g.n; i++) {
        const Account *a = acc_get(acc_find(pname(f, i)));
        names[i] = pname(f, i);
        won[i] = game_player_won(&f->g, i);
        olds[i] = a ? a->score : 0;
        news[i] = game_new_score(olds[i], won[i]);
    }
    if (acc_record_results(names, won, news, f->g.n) != ACC_OK)
        flog(NULL, "ERROR", "khong ghi duoc %s (van %d)", ACCOUNTS_FILE, f->game_id);
    add_history(f, won, olds, news);
    flow_log_end(&f->log, &f->g, winner_name(f->g.winner), won, olds, news);
    int log_ok = close_log(f);
    snprintf(line, sizeof line, "EVT|%s|%s", EV_GAME_END, winner_name(f->g.winner));
    send_all(f, line);
    for (int i = 0; i < f->g.n; i++) {
        int d = news[i] - olds[i];
        snprintf(line, sizeof line, "EVT|%s|%s|%s|%s|%s%d|%d", EV_GAME_RESULT, names[i],
                 game_role_name(f->g.p[i].role), won[i] ? RESULT_WIN : RESULT_LOSE,
                 d > 0 ? "+" : "", d, news[i]);
        send_all(f, line);
    }
    if (log_ok) send_log(f);
}

/* Phong vua ve WAITING: dua nguoi khong con phien ra khoi phong. Quet lai tu dau sau moi
 * nguoi vi lan gui co the long them nguoi roi; tu cuoi len de chu phong chi doi 1 lan. */
static void drop_absent(int rid)
{
    for (;;) {
        const Room *r = room_get(rid);
        int i = r ? r->n - 1 : -1;
        while (i >= 0 && session_find(r->members[i]) >= 0) i--;
        if (i < 0) return;
        room_user_gone(r->members[i]);
    }
}

/* Gui PHASE ENDED, diem, file log, phong ve WAITING + ROOM_INFO, giai phong van. */
static void finish_game(Flow *f)
{
    char line[MAX_LINE];
    snprintf(line, sizeof line, "EVT|%s|%s|%d|0", EV_PHASE, proto_phase_name(PHASE_ENDED),
             f->g.day);
    send_all(f, line);
    score_and_announce(f);
    int rid = f->room_id;
    const Room *r = room_get(rid);
    flog(r ? r->members[0] : NULL, "GAME_END", "room=%d game=%d winner=%s", rid,
         f->game_id, winner_name(f->g.winner));
    free_flow(f);
    if (room_get(rid) == NULL) return;   /* phong da bi xoa: chi con tinh diem */
    room_set_state(rid, ROOM_WAITING);
    drop_absent(rid);
    r = room_get(rid);
    if (r == NULL || room_info_line(rid, "EVT", line, sizeof line) < 0) return;
    /* chep cid truoc: 1 lan gui co the dong client va xoa thanh vien khoi phong */
    int cids[MAX_PLAYERS], k = 0;
    for (int i = 0; i < r->n; i++) {
        int cid = session_find(r->members[i]);
        if (cid >= 0) cids[k++] = cid;
    }
    for (int i = 0; i < k; i++) net_send_line(cids[i], line);
}

static void on_end_timer(void *arg, long long now)
{
    (void)now;
    Flow *f = arg;
    f->end_timer = 0;
    finish_game(f);
}

/* ---- pha va hen gio ---- */
static void step(Flow *f);

static void on_phase_timer(void *arg, long long now)
{
    (void)now;
    Flow *f = arg;
    f->timer = 0;
    step(f);
    flow_after_action(f->used ? f->room_id : 0);
}

static void phase_line(const Flow *f, long long ms_left, char *out, size_t outsz)
{
    if (ms_left < 0) ms_left = 0;
    snprintf(out, outsz, "EVT|%s|%s|%d|%lld", EV_PHASE, proto_phase_name(f->g.phase),
             f->g.day, (ms_left + 999) / 1000);
}

/* Vao pha hien tai cua f->g: huy hen gio cu, dat hen gio moi, gui PHASE. */
static void enter_phase(Flow *f)
{
    char line[160];
    timer_cancel(f->timer);
    f->timer = 0;
    if (f->g.phase == PHASE_ENDED) {
        if (g_quitting && f->end_timer == 0)   /* doi nguoi roi van ra khoi phong */
            f->end_timer = timer_add(util_now_ms(), on_end_timer, f);
        if (f->end_timer == 0) finish_game(f);
        return;
    }
    long long ms = util_scaled_ms(phase_seconds(f->g.phase));
    f->phase_end = util_now_ms() + ms;
    f->timer = timer_add(f->phase_end, on_phase_timer, f);
    if (f->timer == 0) flog(NULL, "ERROR", "khong dat duoc hen gio van %d", f->game_id);
    phase_line(f, ms, line, sizeof line);
    send_all(f, line);
}

static void step(Flow *f)
{
    GameReport rep;
    int nominee = f->g.nominee;   /* advance_final xoa nominee khi sang dem */
    game_advance(&f->g, &rep);
    if (rep.to == PHASE_NIGHT) reset_votes(f);
    flow_log_step(&f->log, &f->g, &rep, nominee);
    emit_report(f, &rep, nominee);
    enter_phase(f);
}

void flow_after_action(int room_id)
{
    Flow *f = room_id > 0 ? find_room_flow(room_id) : NULL;
    while (f && f->used && f->end_timer == 0 && f->g.phase != PHASE_ENDED &&
           game_phase_done(&f->g))
        step(f);
}

/* ---- bat dau ---- */
static void role_line(const Flow *f, int i, char *out, size_t outsz)
{
    char mates[NAMES_LEN];
    int idx[MAX_PLAYERS];
    int k = game_wolf_mates(&f->g, i, idx);
    join_names(f, idx, k, mates, sizeof mates);
    snprintf(out, outsz, "EVT|%s|%s|%s", EV_ROLE, game_role_name(f->g.p[i].role),
             k > 0 ? mates : "-");
}

static void send_roles(const Flow *f)
{
    char line[MAX_LINE];
    for (int i = 0; i < f->g.n; i++) {
        role_line(f, i, line, sizeof line);
        send_to(f, i, line);
    }
}

static Flow *free_slot(void)
{
    for (int i = 0; i < MAX_GAMES; i++)
        if (!g_flows[i].used) return &g_flows[i];
    return NULL;
}

int flow_start(int room_id, uint64_t seed)
{
    const Room *r = room_get(room_id);
    Flow *f = free_slot();
    if (r == NULL || f == NULL || find_room_flow(room_id) != NULL) return -1;
    char names_buf[MAX_PLAYERS][USERNAME_MAX + 1], list[NAMES_LEN], line[MAX_LINE];
    const char *names[MAX_PLAYERS];
    int n = r->n, idx[MAX_PLAYERS];
    for (int i = 0; i < n; i++) {
        snprintf(names_buf[i], sizeof names_buf[i], "%s", r->members[i]);
        names[i] = names_buf[i];
        idx[i] = i;
    }
    memset(f, 0, sizeof *f);
    if (game_init(&f->g, n, names, r->roles, seed) != 0) return -1;
    f->used = 1;
    f->room_id = room_id;
    open_log(f, r);              /* truoc room_set_state: lan gui o do co the long flow_quit */
    room_set_state(room_id, ROOM_PLAYING);   /* huy yeu cau/loi moi cua phong */
    join_names(f, idx, n, list, sizeof list);
    flog(names[0], "GAME_START", "room=%d game=%d n=%d players=%s", room_id, f->game_id, n, list);
    snprintf(line, sizeof line, "EVT|%s|%d|%d|%s", EV_GAME_START, f->game_id, n, list);
    send_all(f, line);
    send_roles(f);
    enter_phase(f);
    return 0;
}

/* ---- tra cuu, roi van ---- */
static Flow *find_user_flow(const char *user, int *idx)
{
    if (user == NULL) return NULL;
    int rid = room_of(user);
    Flow *f = rid > 0 ? find_room_flow(rid) : NULL;
    /* R7: van da ENDED (dang cho ket thuc hoan lai) -> khong con "trong van" */
    if (f == NULL || f->g.phase == PHASE_ENDED) return NULL;
    int i = game_find(&f->g, user);
    if (i < 0 || f->left[i]) return NULL;
    *idx = i;
    return f;
}

int flow_room_playing(int room_id) { return find_room_flow(room_id) != NULL; }

Game *flow_game_of(const char *user, int *room_id)
{
    int idx;
    Flow *f = find_user_flow(user, &idx);
    if (f == NULL) return NULL;
    if (room_id) *room_id = f->room_id;
    return &f->g;
}

static int anyone_left_in(const Flow *f)
{
    for (int i = 0; i < f->g.n; i++)
        if (!f->left[i]) return 1;
    return 0;
}

void flow_quit(const char *user)
{
    int idx;
    Flow *f = find_user_flow(user, &idx);
    if (f == NULL) return;
    GameReport rep;
    int rid = f->room_id;
    int was = g_quitting;          /* flow_quit long nhau (send -> net_close -> on_end) */
    cancel_hold(f, idx);
    cancel_notice(f, idx);
    f->left[idx] = 1;              /* tu day khong nhan tin cua van */
    g_quitting = 1;
    game_quit(&f->g, idx, &rep);
    flow_log_quit(&f->log, &f->g, idx, &rep);
    emit_deaths(f, &rep);
    if (rep.to != rep.from) enter_phase(f);
    if (f->used && f->end_timer == 0 && f->g.phase != PHASE_ENDED && !anyone_left_in(f)) {
        f->g.winner = game_check_win(&f->g);   /* khong con ai: ket thuc ngay */
        f->g.phase = PHASE_ENDED;
        enter_phase(f);
    }
    flow_after_action(rid);
    g_quitting = was;
}

/* ---- giu cho khi mat ket noi ---- */
/* Het han giu cho: nhu chu dong roi van, roi roi phong. Van da ENDED (dang cho
 * end_timer) thi khong tinh la roi van, finish_game se dua ra khoi phong. */
static void on_hold_timer(void *arg, long long now)
{
    (void)now;
    Hold *h = arg;
    char user[USERNAME_MAX + 1];
    h->timer = 0;
    if (h->f->g.phase == PHASE_ENDED) return;
    snprintf(user, sizeof user, "%s", pname(h->f, h->idx));   /* flow_quit co the xoa van */
    flog(user, "QUIT_GAME", "room=%d via=RECONNECT_TIMEOUT", h->f->room_id);
    flow_quit(user);
    room_user_gone(user);
}

static void on_notice_timer(void *arg, long long now);

/* Bao PLAYER_DC, ton 1 token; het token thi hen toi luc co token ke tiep. */
static void tell_off(Hold *h, long long now)
{
    const long long token = DC_NOTICE_SEC * 1000LL;
    long long next = h->full_at - (DC_NOTICE_BURST - 1) * token;   /* luc co token */
    char line[64];
    if (now < next) {
        h->notice = timer_add(next, on_notice_timer, h);
        if (h->notice == 0) flog(NULL, "ERROR", "khong dat duoc hen gio bao rot mang");
        return;
    }
    h->full_at = (h->full_at > now ? h->full_at : now) + token;
    h->told_off = 1;
    snprintf(line, sizeof line, "EVT|%s|%s", EV_PLAYER_DC, pname(h->f, h->idx));
    send_all(h->f, line);
}

static void on_notice_timer(void *arg, long long now)
{
    Hold *h = arg;
    h->notice = 0;
    if (h->f->g.phase == PHASE_ENDED || h->f->left[h->idx] ||
        session_find(pname(h->f, h->idx)) >= 0) return;
    tell_off(h, now);
}

int flow_hold(const char *user)
{
    int idx;
    Flow *f = find_user_flow(user, &idx);
    if (f == NULL) return 0;
    Hold *h = &f->hold[idx];
    int held = h->timer != 0;   /* rot tiep truoc khi flow_back kip chay: chi gia han */
    cancel_hold(f, idx);
    h->f = f;
    h->idx = idx;
    h->timer = timer_add(util_now_ms() + util_scaled_ms(T_RECONNECT), on_hold_timer, h);
    if (h->timer == 0) return 0;
    if (held) return 1;
    gamelog_vote(&f->log, "%s mat ket noi", pname(f, idx));
    tell_off(h, util_now_ms());
    return 1;
}

void flow_back(const char *user)
{
    int idx;
    char line[64];
    Flow *f = find_user_flow(user, &idx);
    /* phien moi co the da bi ngat ngay luc gui ROOM_INFO: van giu cho */
    if (f == NULL || f->hold[idx].timer == 0 || session_find(user) < 0) return;
    Hold *h = &f->hold[idx];
    int told = h->told_off;
    cancel_hold(f, idx);
    cancel_notice(f, idx);
    h->told_off = 0;
    gamelog_vote(&f->log, "%s ket noi lai", pname(f, idx));
    flog(user, "PLAYER_BACK", "room=%d", f->room_id);
    if (!told) return;   /* PLAYER_DC bi hoan, chua ai biet da rot */
    snprintf(line, sizeof line, "EVT|%s|%s", EV_PLAYER_BACK, pname(f, idx));
    /* told_off lai = 1: lan gui long lam user rot tiep, moi nguoi da nhan DC moi */
    for (int i = 0; i < f->g.n && !h->told_off; i++)
        if (i != idx) send_to(f, i, line);
}

/* ---- RESYNC: dung ca khoi truoc roi gui 1 lan, de cac dong luon lien nhau ---- */
typedef struct { char *s; size_t len, cap; int bad; } Block;   /* bad: het bo nho */

static void block_add(Block *b, const char *line)
{
    size_t n = strlen(line);
    if (b->bad) return;
    if (b->len + n + 1 > b->cap) {
        size_t cap = (b->len + n + 1) * 2;
        char *s = realloc(b->s, cap);
        if (s == NULL) {
            b->bad = 1;
            return;
        }
        b->s = s;
        b->cap = cap;
    }
    memcpy(b->s + b->len, line, n);
    b->s[b->len + n] = '\n';
    b->len += n + 1;
}

/* Nguoi tren gian hoac Tho san dang cho ban; -1 neu pha nay khong co. */
static int focus_of(const Flow *f)
{
    switch (f->g.phase) {
    case PHASE_DEFENSE:
    case PHASE_FINAL_VOTE: return f->g.nominee;
    case PHASE_HUNTER:     return game_pending_hunter(&f->g);
    default:               return -1;
    }
}

/* ON/OFF cua ghe i trong khoi gui cho idx: dieu nguoi khac da duoc bao, de khop voi
 * PLAYER_DC/BACK sau do. Nguoi da roi van: co phien hay khong. */
static int shown_on(const Flow *f, int i, int idx)
{
    if (i == idx) return 1;
    if (f->left[i]) return session_find(pname(f, i)) >= 0;
    return !f->hold[i].told_off;
}

/* Danh sach nguoi choi; vai chi co khi da chet (da lat). */
static void resync_players(const Flow *f, int idx, Block *b)
{
    char line[MAX_LINE];
    int focus = focus_of(f);
    size_t m = (size_t)snprintf(line, sizeof line, "EVT|%s|%d|%d|%s|", EV_RESYNC, f->game_id,
                                f->g.n, focus >= 0 ? pname(f, focus) : "-");
    for (int i = 0; i < f->g.n && m < sizeof line; i++) {
        const GamePlayer *p = &f->g.p[i];
        m += (size_t)snprintf(line + m, sizeof line - m, "%s%s:%s:%s:%s", i ? "," : "",
                              p->name, p->alive ? VAL_ALIVE : VAL_DEAD,
                              p->alive ? "-" : game_role_name(p->role),
                              shown_on(f, i, idx) ? VAL_ON : VAL_OFF);
    }
    block_add(b, line);
}

/* Cac dong chi idx duoc biet: vai, ket qua da nhan, binh con lai, phieu can. */
static void resync_private(const Flow *f, int idx, Block *b)
{
    const Game *g = &f->g;
    char line[MAX_LINE];
    role_line(f, idx, line, sizeof line);
    block_add(b, line);
    for (int i = 0; i < f->npriv; i++) {
        const char *body = strchr(f->priv[i].line, '|');   /* bo "OK|" / "EVT|" */
        if (f->priv[i].idx != idx || body == NULL) continue;
        snprintf(line, sizeof line, "EVT|%s|%d|%s", EV_RESYNC_INFO, f->priv[i].night, body + 1);
        block_add(b, line);
    }
    if (!g->p[idx].alive) return;
    if (g->p[idx].role == ROLE_WITCH) {
        int save = 0, poison = 0;
        game_witch_potions(g, &save, &poison);
        snprintf(line, sizeof line, "EVT|%s|%d|%d", EV_POTIONS, save, poison);
        block_add(b, line);
    }
    if (g->phase != PHASE_NIGHT || !game_is_wolf(g->p[idx].role)) return;
    for (int i = 0; i < g->n; i++) {
        int t = f->last_vote[i];
        if (t < 0 || !g->p[i].alive || !g->p[t].alive) continue;
        snprintf(line, sizeof line, "EVT|%s|%s|%s", EV_WOLF_VOTE, pname(f, i), pname(f, t));
        block_add(b, line);
    }
}

void flow_resync(const char *user)
{
    int idx, cid = session_find(user);   /* co the da bi ngat ngay luc gui ROOM_INFO */
    char line[160];
    const Flow *f = find_user_flow(user, &idx);
    if (f == NULL || cid < 0) return;
    Block b = { NULL, 0, 0, 0 };
    resync_players(f, idx, &b);
    resync_private(f, idx, &b);
    phase_line(f, f->phase_end - util_now_ms(), line, sizeof line);
    block_add(&b, line);
    if (b.bad) flog(user, "ERROR", "het bo nho khi gui RESYNC (van %d)", f->game_id);
    else net_send_raw(cid, b.s, b.len);
    free(b.s);
}

void flow_init(void)
{
    memset(g_flows, 0, sizeof g_flows);
    g_quitting = 0;
}

/* Van dang chay khi tat server: ghi log roi bo, khong gui gi cho nguoi choi. */
static void abort_game(Flow *f)
{
    const Room *r = room_get(f->room_id);
    gamelog_line(&f->log, "VAN BI HUY: server dung");
    close_log(f);
    flog(r ? r->members[0] : NULL, "GAME_ABORT", "room=%d game=%d", f->room_id, f->game_id);
    free_flow(f);
}

void flow_free(void)
{
    for (int i = 0; i < MAX_GAMES; i++) {
        Flow *f = &g_flows[i];
        if (!f->used) continue;
        if (f->g.phase == PHASE_ENDED) finish_game(f);   /* dang cho end_timer */
        else abort_game(f);
    }
}
