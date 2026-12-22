/* Luat choi thuan (xem game.h). */
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "game.h"

/* ---- ngau nhien ---- */
static uint64_t splitmix64(uint64_t *s)
{
    uint64_t z = (*s += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

/* So trong [0, k), k > 0; loai bo phan du de khong lech. */
static int rand_below(uint64_t *s, int k)
{
    uint64_t uk = (uint64_t)k;
    uint64_t min = (0 - uk) % uk;      /* 2^64 mod k */
    uint64_t r;
    do r = splitmix64(s); while (r < min);
    return (int)(r % uk);
}

/* ---- chia vai (muc 6.1) ---- */
static int wolf_count(int n)
{
    if (n <= 6) return 1;
    return n <= 9 ? 2 : 3;
}

int game_deal(Role out[], int n, const int roles_on[ROLE__COUNT], uint64_t seed)
{
    /* vai dac biet theo thu tu them vao, kem so nguoi toi thieu */
    static const struct { Role role; int min_n; } specials[] = {
        { ROLE_SEER, 5 }, { ROLE_GUARD, 5 }, { ROLE_WITCH, 6 },
        { ROLE_HUNTER, 7 }, { ROLE_IDIOT, 8 }, { ROLE_ELDER, 9 },
    };
    if (n < MIN_PLAYERS || n > MAX_PLAYERS) return -1;

    int k = 0, wolves = wolf_count(n);
    for (int i = 0; i < wolves; i++) out[k++] = ROLE_WOLF;
    if (wolves >= 2 && roles_on[ROLE_WOLFSEER]) out[0] = ROLE_WOLFSEER;
    for (size_t i = 0; i < sizeof specials / sizeof specials[0]; i++)
        if (n >= specials[i].min_n && roles_on[specials[i].role])
            out[k++] = specials[i].role;
    while (k < n) out[k++] = ROLE_VILLAGER;

    uint64_t s = seed;                  /* Fisher-Yates */
    for (int i = n - 1; i > 0; i--) {
        int j = rand_below(&s, i + 1);
        Role tmp = out[i];
        out[i] = out[j];
        out[j] = tmp;
    }
    return 0;
}

/* ---- khoi tao, tra cuu ---- */
void game_init_fixed(Game *g, int n, const char *const names[], const Role roles[])
{
    memset(g, 0, sizeof *g);
    if (n < 0) n = 0;
    if (n > MAX_PLAYERS) n = MAX_PLAYERS;
    g->n = n;
    g->phase = PHASE_ROLE_REVEAL;
    g->bite = -1;
    g->nominee = -1;
    g->winner = WIN_NONE;
    for (int i = 0; i < n; i++) {
        GamePlayer *p = &g->p[i];
        snprintf(p->name, sizeof p->name, "%s", names[i]);
        p->role = roles[i];
        p->alive = 1;
        p->elder_lives = roles[i] == ROLE_ELDER ? 2 : 0;
    }
    for (int i = 0; i < MAX_PLAYERS; i++) g->wolf_vote[i] = -1;
    g->guard_target = g->guard_prev = -1;
    g->poisoned = -1;
    g->hunter = -1;
    g->after_hunter = PHASE_DISCUSS;
}

int game_init(Game *g, int n, const char *const names[],
              const int roles_on[ROLE__COUNT], uint64_t seed)
{
    Role roles[MAX_PLAYERS];
    if (game_deal(roles, n, roles_on, seed) != 0) return -1;
    game_init_fixed(g, n, names, roles);
    return 0;
}

int game_find(const Game *g, const char *name)
{
    if (name == NULL) return -1;
    for (int i = 0; i < g->n; i++)
        if (strcasecmp(g->p[i].name, name) == 0) return i;
    return -1;
}

int game_is_wolf(Role r)
{
    return r == ROLE_WOLF || r == ROLE_WOLFSEER;
}

int game_wolf_mates(const Game *g, int a, int out[])
{
    if (a < 0 || a >= g->n || !game_is_wolf(g->p[a].role)) return 0;
    int k = 0;
    for (int i = 0; i < g->n; i++)
        if (i != a && game_is_wolf(g->p[i].role)) out[k++] = i;
    return k;
}

const char *game_role_name(Role r)
{
    if (r == ROLE_WOLF) return ROLE_NAME_WOLF;
    if (r == ROLE_VILLAGER) return ROLE_NAME_VILLAGER;
    return proto_role_name((SpecialRole)r);   /* NULL neu ngoai khoang */
}

/* ---- kiem tra chung (thu tu: trong van, con song, pha, vai) ---- */
static int alive_target(const Game *g, int t)
{
    return t >= 0 && t < g->n && g->p[t].alive;
}

static GameErr check_actor(const Game *g, int a, GamePhase phase)
{
    if (a < 0 || a >= g->n) return GE_NOT_IN_GAME;
    if (!g->p[a].alive) return GE_DEAD;
    if (g->phase != phase) return GE_WRONG_PHASE;
    return GE_OK;
}

static GameErr check_role(const Game *g, int a, GamePhase phase, Role role)
{
    GameErr e = check_actor(g, a, phase);
    if (e == GE_OK && g->p[a].role != role) e = GE_WRONG_ROLE;
    return e;
}

/* ---- hanh dong ban dem (muc 6.3) ---- */
GameErr game_wolf_vote(Game *g, int a, int t)
{
    GameErr e = check_actor(g, a, PHASE_NIGHT);
    if (e != GE_OK) return e;
    if (!game_is_wolf(g->p[a].role)) return GE_WRONG_ROLE;
    if (!alive_target(g, t) || game_is_wolf(g->p[t].role)) return GE_BAD_TARGET;
    g->wolf_vote[a] = t;                /* duoc doi phieu */
    return GE_OK;
}

GameErr game_wolfseer(Game *g, int a, int t, int *is_seer)
{
    GameErr e = check_role(g, a, PHASE_NIGHT, ROLE_WOLFSEER);
    if (e != GE_OK) return e;
    if (g->wolfseer_done) return GE_ALREADY;
    if (!alive_target(g, t) || t == a) return GE_BAD_TARGET;
    g->wolfseer_done = 1;
    *is_seer = g->p[t].role == ROLE_SEER;
    return GE_OK;
}

GameErr game_see(Game *g, int a, int t, int *is_wolf)
{
    GameErr e = check_role(g, a, PHASE_NIGHT, ROLE_SEER);
    if (e != GE_OK) return e;
    if (g->seer_done) return GE_ALREADY;
    if (!alive_target(g, t) || t == a) return GE_BAD_TARGET;
    g->seer_done = 1;
    *is_wolf = game_is_wolf(g->p[t].role);
    return GE_OK;
}

GameErr game_guard(Game *g, int a, int t)
{
    GameErr e = check_role(g, a, PHASE_NIGHT, ROLE_GUARD);
    if (e != GE_OK) return e;
    if (g->guard_target >= 0) return GE_ALREADY;
    if (!alive_target(g, t) || t == a || t == g->guard_prev) return GE_BAD_TARGET;
    g->guard_target = t;
    return GE_OK;
}

/* ---- Phu thuy ---- */
static GameErr check_witch(const Game *g, int a)
{
    GameErr e = check_role(g, a, PHASE_WITCH, ROLE_WITCH);
    if (e == GE_OK && g->witch_skipped) e = GE_ALREADY;
    return e;
}

/* Con binh nao dung duoc dem nay khong. */
static int witch_has_work(const Game *g)
{
    return (!g->save_used && alive_target(g, g->bite)) || !g->poison_used;
}

GameErr game_witch_save(Game *g, int a)
{
    GameErr e = check_witch(g, a);
    if (e != GE_OK) return e;
    if (g->save_used) return GE_NO_POTION;
    if (!alive_target(g, g->bite)) return GE_NO_BITE;
    g->save_used = 1;                   /* mat binh ke ca khi da duoc bao ve */
    g->saved = 1;
    return GE_OK;
}

GameErr game_witch_poison(Game *g, int a, int t)
{
    GameErr e = check_witch(g, a);
    if (e != GE_OK) return e;
    if (g->poison_used) return GE_NO_POTION;
    if (!alive_target(g, t) || t == a) return GE_BAD_TARGET;
    g->poison_used = 1;
    g->poisoned = t;
    return GE_OK;
}

GameErr game_witch_skip(Game *g, int a)
{
    GameErr e = check_witch(g, a);
    if (e != GE_OK) return e;
    g->witch_skipped = 1;
    return GE_OK;
}

/* ---- tinh dem (muc 6.3, 6.4) ---- */
static void enter_night(Game *g)
{
    g->phase = PHASE_NIGHT;
    g->day++;
    g->bite = g->nominee = -1;
    for (int i = 0; i < MAX_PLAYERS; i++) g->wolf_vote[i] = -1;
    g->seer_done = g->wolfseer_done = 0;
    g->guard_target = -1;
    g->saved = g->witch_skipped = 0;
    g->poisoned = -1;
    g->hunter = -1;
}

/* Nguoi nhieu phieu Soi nhat; -1 neu hoa hoac khong ai bo phieu. */
static int tally_bite(const Game *g)
{
    int cnt[MAX_PLAYERS] = { 0 };
    for (int i = 0; i < g->n; i++) {
        int t = g->wolf_vote[i];
        if (g->p[i].alive && game_is_wolf(g->p[i].role) && alive_target(g, t))
            cnt[t]++;
    }
    int best = -1, top = 0, tie = 0;
    for (int i = 0; i < g->n; i++) {
        if (cnt[i] > top) { best = i; top = cnt[i]; tie = 0; }
        else if (top > 0 && cnt[i] == top) tie = 1;
    }
    return tie ? -1 : best;
}

/* Chet, lat vai; Tho san (chua roi van) duoc cho ban. */
static void kill_player(Game *g, int i, DeathCause cause, GameReport *rep)
{
    g->p[i].alive = 0;
    rep->deaths[rep->ndeaths].idx = i;
    rep->deaths[rep->ndeaths].cause = cause;
    rep->ndeaths++;
    if (g->p[i].role == ROLE_HUNTER && !g->p[i].quit) g->hunter = i;
}

static void resolve_night(Game *g, GameReport *rep)
{
    int bitten = g->bite;
    if (!alive_target(g, bitten) || bitten == g->guard_target || g->saved)
        bitten = -1;
    if (bitten >= 0 && g->p[bitten].elder_lives > 1) {
        g->p[bitten].elder_lives--;     /* Gia lang mat 1 mang, van song */
        rep->elder_hit = 1;
        bitten = -1;
    }
    /* theo thu tu ghe de khong lo ai bi can, ai bi doc */
    for (int i = 0; i < g->n; i++) {
        if (!g->p[i].alive) continue;
        if (i == g->poisoned) kill_player(g, i, DC_POISONED, rep);
        else if (i == bitten) kill_player(g, i, DC_BITTEN, rep);
    }
    g->guard_prev = g->guard_target;
    g->after_hunter = PHASE_DISCUSS;
    g->phase = PHASE_DAY_ANNOUNCE;
}

static void advance_night(Game *g, GameReport *rep)
{
    g->bite = tally_bite(g);
    int witch = 0;
    for (int i = 0; i < g->n; i++)
        if (g->p[i].alive && g->p[i].role == ROLE_WITCH) witch = 1;
    if (witch && witch_has_work(g)) {
        g->phase = PHASE_WITCH;
        rep->bite = g->bite;            /* bao ca khi nguoi do duoc bao ve */
    } else {
        resolve_night(g, rep);
    }
}

/* Moi vai dem con song da hanh dong xong. */
static int night_done(const Game *g)
{
    int target = -1;
    for (int i = 0; i < g->n; i++) {
        const GamePlayer *p = &g->p[i];
        if (!p->alive) continue;
        if (game_is_wolf(p->role)) {    /* moi Soi chon cung 1 nguoi */
            int t = g->wolf_vote[i];
            if (!alive_target(g, t) || (target >= 0 && t != target)) return 0;
            target = t;
        }
        if (p->role == ROLE_SEER && !g->seer_done) return 0;
        if (p->role == ROLE_WOLFSEER && !g->wolfseer_done) return 0;
        if (p->role == ROLE_GUARD && g->guard_target < 0) return 0;
    }
    return 1;
}

static int witch_done(const Game *g)
{
    if (g->witch_skipped || !witch_has_work(g)) return 1;
    for (int i = 0; i < g->n; i++)
        if (g->p[i].alive && g->p[i].role == ROLE_WITCH) return 0;
    return 1;
}

/* ---- Task 3: ban ngay, tho san, roi van, trinh tu pha, chat (stub) ---- */
GameErr game_nominate(Game *g, int a, int t)
{
    (void)g; (void)a; (void)t;
    return GE_WRONG_PHASE;
}

GameErr game_final(Game *g, int a, int fv)
{
    (void)g; (void)a; (void)fv;
    return GE_WRONG_PHASE;
}

GameErr game_shoot(Game *g, int a, int t)
{
    (void)g; (void)a; (void)t;
    return GE_WRONG_PHASE;
}

void game_quit(Game *g, int a, GameReport *rep)
{
    (void)g; (void)a; (void)rep;
}

/* Cac pha ban ngay va HUNTER: Task 3 */
int game_phase_done(const Game *g)
{
    switch (g->phase) {
    case PHASE_NIGHT: return night_done(g);
    case PHASE_WITCH: return witch_done(g);
    default:          return 0;
    }
}

static void report_init(GameReport *rep, GamePhase from)
{
    memset(rep, 0, sizeof *rep);
    rep->from = rep->to = from;
    rep->bite = rep->nominee = rep->hanged = -1;
    for (int i = 0; i < MAX_PLAYERS; i++) rep->votes[i] = -2;
    rep->winner = WIN_NONE;
}

void game_advance(Game *g, GameReport *rep)
{
    report_init(rep, g->phase);
    switch (g->phase) {
    case PHASE_ROLE_REVEAL: enter_night(g); break;
    case PHASE_NIGHT:       advance_night(g, rep); break;
    case PHASE_WITCH:       resolve_night(g, rep); break;
    default:                break;     /* Task 3 */
    }
    rep->to = g->phase;
}

ChatChan game_chat_channel(const Game *g, int a)
{
    (void)g; (void)a;
    return CH_NONE;
}

Winner game_check_win(const Game *g)
{
    (void)g;
    return WIN_NONE;
}

/* ---- Task 4: tinh diem (stub) ---- */
int game_player_won(const Game *g, int a)
{
    (void)g; (void)a;
    return 0;
}

int game_new_score(int old, int won)
{
    (void)won;
    return old;
}
