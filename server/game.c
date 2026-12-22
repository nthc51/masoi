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
    g->shot_target = -1;
    for (int i = 0; i < MAX_PLAYERS; i++) g->nom_vote[i] = -2;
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

/* ---- doc trang thai ---- */
void game_witch_potions(const Game *g, int *save_left, int *poison_left)
{
    *save_left = !g->save_used;
    *poison_left = !g->poison_used;
}

int game_pending_hunter(const Game *g)
{
    return (g->hunter >= 0 && g->hunter < g->n) ? g->hunter : -1;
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

static int has_living_witch(const Game *g)
{
    for (int i = 0; i < g->n; i++)
        if (g->p[i].alive && g->p[i].role == ROLE_WITCH) return 1;
    return 0;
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

/* Nguoi nhieu phieu nhat (>= 1); -1 neu hoa hoac khong ai co phieu. */
static int top_unique(const int cnt[], int n)
{
    int best = -1, top = 0, tie = 0;
    for (int i = 0; i < n; i++) {
        if (cnt[i] > top) { best = i; top = cnt[i]; tie = 0; }
        else if (top > 0 && cnt[i] == top) tie = 1;
    }
    return tie ? -1 : best;
}

/* Nguoi Soi chon can; -1 neu hoa hoac khong ai bo phieu. */
static int tally_bite(const Game *g)
{
    int cnt[MAX_PLAYERS] = { 0 };
    for (int i = 0; i < g->n; i++) {
        int t = g->wolf_vote[i];
        if (g->p[i].alive && game_is_wolf(g->p[i].role) && alive_target(g, t))
            cnt[t]++;
    }
    return top_unique(cnt, g->n);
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
    /* bi doc thi chet vi doc, khong tinh mat mang */
    if (bitten >= 0 && bitten != g->poisoned && g->p[bitten].elder_lives > 1) {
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
    /* luon co pha khi Phu thuy song: bo pha se lo viec da het binh */
    if (has_living_witch(g)) {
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
    if (!has_living_witch(g) || g->witch_skipped) return 1;
    int acted = g->saved || g->poisoned >= 0;
    return acted && !witch_has_work(g);
}

/* ---- thang thua (muc 6.6) ---- */
Winner game_check_win(const Game *g)
{
    if (g->winner == WIN_IDIOT) return WIN_IDIOT;   /* xet truoc moi dieu kien */
    int wolves = 0, others = 0;
    for (int i = 0; i < g->n; i++) {
        if (!g->p[i].alive) continue;
        if (game_is_wolf(g->p[i].role)) wolves++;
        else others++;
    }
    if (wolves == 0) return WIN_VILLAGE;
    return wolves >= others ? WIN_WOLVES : WIN_NONE;
}

/* Co ben thang thi ket thuc van. */
static int end_if_won(Game *g)
{
    Winner w = game_check_win(g);
    if (w == WIN_NONE) return 0;
    g->winner = w;
    g->phase = PHASE_ENDED;
    return 1;
}

static void end_or(Game *g, GamePhase next)
{
    if (end_if_won(g)) return;
    if (next == PHASE_NIGHT) enter_night(g);
    else g->phase = next;
}

/* ---- ban ngay va Tho san (muc 6.4, 6.5) ---- */
GameErr game_nominate(Game *g, int a, int t)
{
    GameErr e = check_actor(g, a, PHASE_NOMINATE);
    if (e != GE_OK) return e;
    if (g->nom_vote[a] != -2) return GE_ALREADY;
    if (t != -1 && (!alive_target(g, t) || t == a)) return GE_BAD_TARGET;
    g->nom_vote[a] = t;
    return GE_OK;
}

GameErr game_final(Game *g, int a, int fv)
{
    GameErr e = check_actor(g, a, PHASE_FINAL_VOTE);
    if (e != GE_OK) return e;
    if (a == g->nominee) return GE_WRONG_ROLE;
    if (g->final_vote[a] != FV_NONE) return GE_ALREADY;
    if (!alive_target(g, g->nominee) || (fv != FV_HANG && fv != FV_SPARE))
        return GE_BAD_TARGET;
    g->final_vote[a] = fv;
    return GE_OK;
}

/* Tho san da chet van ban duoc: khong kiem tra con song. */
GameErr game_shoot(Game *g, int a, int t)
{
    if (a < 0 || a >= g->n) return GE_NOT_IN_GAME;
    if (g->phase != PHASE_HUNTER) return GE_WRONG_PHASE;
    if (a != g->hunter) return GE_WRONG_ROLE;
    if (g->shot_done) return GE_ALREADY;
    if (!alive_target(g, t) || t == a) return GE_BAD_TARGET;
    g->shot_done = 1;
    g->shot_target = t;
    return GE_OK;
}

/* ---- ket thuc som ---- */
static int nominate_done(const Game *g)
{
    for (int i = 0; i < g->n; i++)
        if (g->p[i].alive && g->nom_vote[i] == -2) return 0;
    return 1;
}

static int final_done(const Game *g)
{
    if (!alive_target(g, g->nominee)) return 1;
    for (int i = 0; i < g->n; i++)
        if (i != g->nominee && g->p[i].alive && g->final_vote[i] == FV_NONE)
            return 0;
    return 1;
}

/* Da ban, khong con Tho san cho ban, hoac khong con ai de ban. */
static int hunter_done(const Game *g)
{
    if (g->hunter < 0 || g->shot_done) return 1;
    for (int i = 0; i < g->n; i++)
        if (i != g->hunter && g->p[i].alive) return 0;
    return 1;
}

int game_phase_done(const Game *g)
{
    switch (g->phase) {
    case PHASE_NIGHT:      return night_done(g);
    case PHASE_WITCH:      return witch_done(g);
    case PHASE_HUNTER:     return hunter_done(g);
    case PHASE_NOMINATE:   return nominate_done(g);
    case PHASE_DEFENSE:    return !alive_target(g, g->nominee);
    case PHASE_FINAL_VOTE: return final_done(g);
    case PHASE_ENDED:      return 1;
    default:               return 0;     /* cac pha chay het gio */
    }
}

/* ---- trinh tu pha ---- */
static void report_init(GameReport *rep, GamePhase from)
{
    memset(rep, 0, sizeof *rep);
    rep->from = rep->to = from;
    rep->bite = rep->nominee = rep->hanged = -1;
    for (int i = 0; i < MAX_PLAYERS; i++) rep->votes[i] = -2;
    rep->winner = WIN_NONE;
}

static void enter_hunter(Game *g, GamePhase after)
{
    g->shot_done = 0;
    g->shot_target = -1;
    g->after_hunter = after;
    g->phase = PHASE_HUNTER;
}

static void advance_day_announce(Game *g)
{
    if (g->hunter >= 0) enter_hunter(g, PHASE_DISCUSS); /* ban truoc, xet sau */
    else end_or(g, PHASE_DISCUSS);
}

static void advance_discuss(Game *g)
{
    for (int i = 0; i < MAX_PLAYERS; i++) g->nom_vote[i] = -2;
    g->phase = PHASE_NOMINATE;
}

/* Phieu cua nguoi chet va phieu cho nguoi chet khong duoc dem. */
static void advance_nominate(Game *g, GameReport *rep)
{
    int cnt[MAX_PLAYERS] = { 0 };
    for (int i = 0; i < g->n; i++) {
        if (!g->p[i].alive) continue;
        rep->votes[i] = g->nom_vote[i];
        if (alive_target(g, g->nom_vote[i])) cnt[g->nom_vote[i]]++;
    }
    int top = top_unique(cnt, g->n);
    rep->nominee = top;
    if (top < 0) {
        enter_night(g);
        return;
    }
    g->nominee = top;
    g->phase = PHASE_DEFENSE;
}

static void advance_defense(Game *g)
{
    if (!alive_target(g, g->nominee)) {
        enter_night(g);
        return;
    }
    for (int i = 0; i < MAX_PLAYERS; i++) g->final_vote[i] = FV_NONE;
    g->phase = PHASE_FINAL_VOTE;
}

static void hang_player(Game *g, int t, GameReport *rep)
{
    rep->hanged = t;
    kill_player(g, t, DC_HANGED, rep);
    if (g->p[t].role == ROLE_IDIOT) {
        g->winner = WIN_IDIOT;
        g->phase = PHASE_ENDED;
    } else if (g->hunter >= 0) {
        enter_hunter(g, PHASE_NIGHT);
    } else {
        end_or(g, PHASE_NIGHT);
    }
}

static void advance_final(Game *g, GameReport *rep)
{
    for (int i = 0; i < g->n; i++) {
        int fv = g->p[i].alive && i != g->nominee ? g->final_vote[i] : FV_NONE;
        rep->votes[i] = fv;
        rep->hang += fv == FV_HANG;
        rep->spare += fv == FV_SPARE;
    }
    if (alive_target(g, g->nominee) && rep->hang > rep->spare)
        hang_player(g, g->nominee, rep);
    else
        end_or(g, PHASE_NIGHT);
}

static void advance_hunter(Game *g, GameReport *rep)
{
    if (g->hunter >= 0 && g->shot_done && alive_target(g, g->shot_target))
        kill_player(g, g->shot_target, DC_SHOT, rep);
    g->hunter = -1;
    end_or(g, g->after_hunter);
}

void game_advance(Game *g, GameReport *rep)
{
    report_init(rep, g->phase);
    switch (g->phase) {
    case PHASE_ROLE_REVEAL:  enter_night(g); break;
    case PHASE_NIGHT:        advance_night(g, rep); break;
    case PHASE_WITCH:        resolve_night(g, rep); break;
    case PHASE_DAY_ANNOUNCE: advance_day_announce(g); break;
    case PHASE_HUNTER:       advance_hunter(g, rep); break;
    case PHASE_DISCUSS:      advance_discuss(g); break;
    case PHASE_NOMINATE:     advance_nominate(g, rep); break;
    case PHASE_DEFENSE:      advance_defense(g); break;
    case PHASE_FINAL_VOTE:   advance_final(g, rep); break;
    default:                 break;      /* ENDED: khong doi */
    }
    rep->to = g->phase;
    rep->winner = g->winner;
}

/* ---- roi van (muc 6.7) ---- */
void game_quit(Game *g, int a, GameReport *rep)
{
    report_init(rep, g->phase);
    rep->winner = g->winner;
    if (a < 0 || a >= g->n || g->phase == PHASE_ENDED || g->p[a].quit) return;

    g->p[a].quit = 1;
    if (g->hunter == a) {                /* roi van thi khong duoc ban */
        g->hunter = -1;
        g->shot_target = -1;
    }
    if (!g->p[a].alive) return;

    g->wolf_vote[a] = -1;
    kill_player(g, a, DC_QUIT, rep);
    /* Con Tho san cho ban thi ban truoc, xet thang khi roi pha HUNTER. */
    if (g->phase != PHASE_HUNTER && g->hunter < 0) end_if_won(g);
    rep->to = g->phase;
    rep->winner = g->winner;
}

/* ---- kenh chat ---- */
ChatChan game_chat_channel(const Game *g, int a)
{
    if (a < 0 || a >= g->n) return CH_NONE;
    if (!g->p[a].alive) return CH_DEAD;
    switch (g->phase) {
    case PHASE_ROLE_REVEAL:
    case PHASE_NIGHT:
    case PHASE_WITCH:   return game_is_wolf(g->p[a].role) ? CH_WOLF : CH_NONE;
    case PHASE_DEFENSE: return a == g->nominee ? CH_PUBLIC : CH_NONE;
    case PHASE_ENDED:   return CH_NONE;
    default:            return CH_PUBLIC;
    }
}

/* ---- tinh diem (muc 6.7, 6.8) ---- */
/* Thang theo phe, ke ca da chet; roi van luon thua; chua xong van thi 0. */
int game_player_won(const Game *g, int a)
{
    if (a < 0 || a >= g->n || g->p[a].quit) return 0;
    Role r = g->p[a].role;
    switch (g->winner) {
    case WIN_WOLVES:  return game_is_wolf(r);
    case WIN_VILLAGE: return !game_is_wolf(r) && r != ROLE_IDIOT;
    case WIN_IDIOT:   return r == ROLE_IDIOT;
    default:          return 0;
    }
}

int game_new_score(int old, int won)
{
    int score = won ? old + SCORE_WIN : old - SCORE_LOSS;
    return score < 0 ? 0 : score;
}
