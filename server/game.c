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

/* ---- Task 2: hanh dong ban dem (stub) ---- */
GameErr game_wolf_vote(Game *g, int a, int t)
{
    (void)g; (void)a; (void)t;
    return GE_WRONG_PHASE;
}

GameErr game_wolfseer(Game *g, int a, int t, int *is_seer)
{
    (void)g; (void)a; (void)t; (void)is_seer;
    return GE_WRONG_PHASE;
}

GameErr game_see(Game *g, int a, int t, int *is_wolf)
{
    (void)g; (void)a; (void)t; (void)is_wolf;
    return GE_WRONG_PHASE;
}

GameErr game_guard(Game *g, int a, int t)
{
    (void)g; (void)a; (void)t;
    return GE_WRONG_PHASE;
}

GameErr game_witch_save(Game *g, int a)
{
    (void)g; (void)a;
    return GE_WRONG_PHASE;
}

GameErr game_witch_poison(Game *g, int a, int t)
{
    (void)g; (void)a; (void)t;
    return GE_WRONG_PHASE;
}

GameErr game_witch_skip(Game *g, int a)
{
    (void)g; (void)a;
    return GE_WRONG_PHASE;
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

/* Task 2 (ROLE_REVEAL, NIGHT, WITCH) va Task 3 (cac pha con lai) */
int game_phase_done(const Game *g)
{
    (void)g;
    return 0;
}

void game_advance(Game *g, GameReport *rep)
{
    (void)g; (void)rep;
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
