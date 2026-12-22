/* Unit test cho server/game.c (luat choi thuan, khong can mang). */
#include <stdio.h>
#include <string.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../server/game.h"

static int g_checks, g_fails;

#define CHECK(cond) do { \
        g_checks++; \
        if (!(cond)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

static const char *const NAMES[MAX_PLAYERS] = {
    "alice", "Bob", "carol", "dave", "eve", "frank",
    "grace", "heidi", "ivan", "judy", "ken", "leo"
};

static void count_roles(const Role r[], int n, int cnt[ROLE__ALL])
{
    memset(cnt, 0, sizeof(int) * ROLE__ALL);
    for (int i = 0; i < n; i++)
        if (r[i] >= 0 && r[i] < ROLE__ALL) cnt[r[i]]++;
}

static void set_mask(int on[ROLE__COUNT], int mask)
{
    for (int i = 0; i < ROLE__COUNT; i++) on[i] = (mask >> i) & 1;
}

/* Bang 6.1 viet tay, doc lap voi game.c. */
static void expected_counts(int n, const int on[ROLE__COUNT], int cnt[ROLE__ALL])
{
    static const int wolves[13]  = { 0,0,0,0,0, 1,1,2,2,2,3,3,3 };
    static const int seer[13]    = { 0,0,0,0,0, 1,1,1,1,1,1,1,1 };
    static const int guard[13]   = { 0,0,0,0,0, 1,1,1,1,1,1,1,1 };
    static const int witch[13]   = { 0,0,0,0,0, 0,1,1,1,1,1,1,1 };
    static const int hunter[13]  = { 0,0,0,0,0, 0,0,1,1,1,1,1,1 };
    static const int idiot[13]   = { 0,0,0,0,0, 0,0,0,1,1,1,1,1 };
    static const int elder[13]   = { 0,0,0,0,0, 0,0,0,0,1,1,1,1 };

    memset(cnt, 0, sizeof(int) * ROLE__ALL);
    cnt[ROLE_WOLF] = wolves[n];
    if (on[ROLE_WOLFSEER] && wolves[n] >= 2) { cnt[ROLE_WOLFSEER] = 1; cnt[ROLE_WOLF]--; }
    cnt[ROLE_SEER]   = seer[n]   && on[ROLE_SEER];
    cnt[ROLE_GUARD]  = guard[n]  && on[ROLE_GUARD];
    cnt[ROLE_WITCH]  = witch[n]  && on[ROLE_WITCH];
    cnt[ROLE_HUNTER] = hunter[n] && on[ROLE_HUNTER];
    cnt[ROLE_IDIOT]  = idiot[n]  && on[ROLE_IDIOT];
    cnt[ROLE_ELDER]  = elder[n]  && on[ROLE_ELDER];
    int used = 0;
    for (int i = 0; i < ROLE__ALL; i++) used += cnt[i];
    cnt[ROLE_VILLAGER] = n - used;
}

/* Chia vai voi mask cho truoc roi dem. */
static void deal_counts(int n, int mask, int cnt[ROLE__ALL])
{
    Role out[MAX_PLAYERS];
    int on[ROLE__COUNT];
    set_mask(on, mask);
    CHECK(game_deal(out, n, on, 7) == 0);
    count_roles(out, n, cnt);
}

static void test_deal_table(void)
{
    for (int n = MIN_PLAYERS; n <= MAX_PLAYERS; n++) {
        for (int mask = 0; mask < (1 << ROLE__COUNT); mask++) {
            int on[ROLE__COUNT], want[ROLE__ALL], got[ROLE__ALL];
            set_mask(on, mask);
            expected_counts(n, on, want);
            deal_counts(n, mask, got);
            CHECK(memcmp(want, got, sizeof want) == 0);
        }
    }
}

static void test_deal_examples(void)
{
    const int all = (1 << ROLE__COUNT) - 1;
    int c[ROLE__ALL];

    deal_counts(5, all, c);      /* WOLFSEER bat nhung chi 1 Soi */
    CHECK(c[ROLE_WOLF] == 1 && c[ROLE_WOLFSEER] == 0);
    CHECK(c[ROLE_SEER] == 1 && c[ROLE_GUARD] == 1 && c[ROLE_VILLAGER] == 2);

    deal_counts(7, all, c);
    CHECK(c[ROLE_WOLF] == 1 && c[ROLE_WOLFSEER] == 1 && c[ROLE_VILLAGER] == 1);
    CHECK(c[ROLE_SEER] == 1 && c[ROLE_GUARD] == 1);
    CHECK(c[ROLE_WITCH] == 1 && c[ROLE_HUNTER] == 1);

    deal_counts(7, all & ~(1 << ROLE_WOLFSEER), c);
    CHECK(c[ROLE_WOLF] == 2 && c[ROLE_WOLFSEER] == 0);

    deal_counts(12, all, c);
    CHECK(c[ROLE_WOLF] == 2 && c[ROLE_WOLFSEER] == 1 && c[ROLE_VILLAGER] == 3);
    CHECK(c[ROLE_SEER] + c[ROLE_GUARD] + c[ROLE_WITCH] + c[ROLE_HUNTER]
          + c[ROLE_IDIOT] + c[ROLE_ELDER] == 6);

    deal_counts(9, all & ~((1 << ROLE_SEER) | (1 << ROLE_ELDER)), c);
    /* 1 Dan lang san co + 2 thay cho SEER, ELDER */
    CHECK(c[ROLE_SEER] == 0 && c[ROLE_ELDER] == 0 && c[ROLE_VILLAGER] == 3);
}

static void test_deal_bad_n(void)
{
    Role out[MAX_PLAYERS + 1];
    int on[ROLE__COUNT] = { 0 };
    CHECK(game_deal(out, 4, on, 1) == -1);
    CHECK(game_deal(out, 13, on, 1) == -1);
    CHECK(game_deal(out, 0, on, 1) == -1);
    Game g;
    CHECK(game_init(&g, 4, NAMES, on, 1) == -1);
}

static void test_deal_shuffle(void)
{
    int on[ROLE__COUNT];
    set_mask(on, (1 << ROLE__COUNT) - 1);
    Role a[MAX_PLAYERS], b[MAX_PLAYERS], first[MAX_PLAYERS];
    CHECK(game_deal(a, 12, on, 12345) == 0);
    CHECK(game_deal(b, 12, on, 12345) == 0);
    CHECK(memcmp(a, b, sizeof a) == 0);

    int differs = 0, c0[ROLE__ALL], c[ROLE__ALL];
    CHECK(game_deal(first, 12, on, 1) == 0);
    count_roles(first, 12, c0);
    for (uint64_t s = 2; s <= 10; s++) {
        CHECK(game_deal(a, 12, on, s) == 0);
        if (memcmp(a, first, sizeof a) != 0) differs = 1;
        count_roles(a, 12, c);
        CHECK(memcmp(c, c0, sizeof c) == 0);
    }
    CHECK(differs);

    int off[ROLE__COUNT] = { 0 }, hits[5] = { 0 };
    for (uint64_t s = 1; s <= 2000; s++) {
        game_deal(a, 5, off, s);
        for (int i = 0; i < 5; i++) hits[i] += (a[i] == ROLE_WOLF);
    }
    for (int i = 0; i < 5; i++) CHECK(hits[i] >= 300 && hits[i] <= 500);
}

static void test_init_find(void)
{
    int on[ROLE__COUNT];
    set_mask(on, (1 << ROLE__COUNT) - 1);
    Game g;
    memset(&g, 0x5a, sizeof g);
    CHECK(game_init(&g, 9, NAMES, on, 99) == 0);
    CHECK(g.n == 9);
    CHECK(g.phase == PHASE_ROLE_REVEAL);
    CHECK(g.day == 0);
    CHECK(g.winner == WIN_NONE);
    CHECK(g.bite == -1 && g.nominee == -1);

    int elders = 0;
    for (int i = 0; i < g.n; i++) {
        CHECK(strcmp(g.p[i].name, NAMES[i]) == 0);
        CHECK(g.p[i].alive && !g.p[i].quit);
        CHECK(g.p[i].elder_lives == (g.p[i].role == ROLE_ELDER ? 2 : 0));
        elders += g.p[i].role == ROLE_ELDER;
    }
    CHECK(elders == 1);

    CHECK(game_find(&g, "BOB") == 1);
    CHECK(game_find(&g, "bob") == 1);
    CHECK(game_find(&g, "zzz") == -1);
    CHECK(game_find(&g, "judy") == -1);   /* ngoai n = 9 */
    CHECK(game_find(&g, NULL) == -1);
}

static void test_wolf_mates(void)
{
    const Role roles[7] = { ROLE_WOLF, ROLE_VILLAGER, ROLE_WOLFSEER, ROLE_SEER,
                            ROLE_ELDER, ROLE_VILLAGER, ROLE_VILLAGER };
    Game g;
    game_init_fixed(&g, 7, NAMES, roles);
    CHECK(g.n == 7 && g.phase == PHASE_ROLE_REVEAL && g.day == 0);
    CHECK(g.p[4].elder_lives == 2 && g.p[0].elder_lives == 0);
    CHECK(g.p[2].role == ROLE_WOLFSEER && g.p[2].alive);

    int out[MAX_PLAYERS];
    CHECK(game_wolf_mates(&g, 0, out) == 1 && out[0] == 2);
    CHECK(game_wolf_mates(&g, 2, out) == 1 && out[0] == 0);
    CHECK(game_wolf_mates(&g, 1, out) == 0);
    CHECK(game_wolf_mates(&g, 3, out) == 0);
    CHECK(game_wolf_mates(&g, -1, out) == 0);
    CHECK(game_wolf_mates(&g, 7, out) == 0);
}

static int name_is(const char *got, const char *want)
{
    return got != NULL && strcmp(got, want) == 0;
}

static void test_names(void)
{
    CHECK(name_is(game_role_name(ROLE_WOLF), "WOLF"));
    CHECK(name_is(game_role_name(ROLE_VILLAGER), "VILLAGER"));
    CHECK(name_is(game_role_name(ROLE_WITCH), "WITCH"));
    CHECK(game_role_name(ROLE__ALL) == NULL);
    CHECK(game_role_name(-1) == NULL);

    CHECK(game_is_wolf(ROLE_WOLF) && game_is_wolf(ROLE_WOLFSEER));
    CHECK(!game_is_wolf(ROLE_VILLAGER) && !game_is_wolf(ROLE_SEER));

    CHECK(name_is(proto_phase_name(PHASE_ROLE_REVEAL), "ROLE_REVEAL"));
    CHECK(name_is(proto_phase_name(PHASE_FINAL_VOTE), "FINAL_VOTE"));
    CHECK(name_is(proto_phase_name(PHASE_ENDED), "ENDED"));
    CHECK(proto_phase_name(PHASE__COUNT) == NULL);
    CHECK(proto_phase_name((GamePhase)-1) == NULL);
}

/* ---- Task 2: ban dem ---- */
enum { ANN, BOB, CID, DAN, EVE, FAY, GUS };

static const char *const N7[7] = { "ann", "bob", "cid", "dan", "eve", "fay", "gus" };
static const Role R7[7] = { ROLE_WOLF, ROLE_WOLFSEER, ROLE_SEER, ROLE_GUARD,
                            ROLE_WITCH, ROLE_HUNTER, ROLE_ELDER };

static void setup7(Game *g)
{
    GameReport r;
    game_init_fixed(g, 7, N7, R7);
    game_advance(g, &r);
    CHECK(g->phase == PHASE_NIGHT && g->day == 1);
}

/* Ket thuc pha; rep bi lam ban truoc de bat loi quen khoi tao. */
static void step(Game *g, GameReport *rep)
{
    memset(rep, 0x5a, sizeof *rep);
    game_advance(g, rep);
}

static void wolves_bite(Game *g, int t)
{
    CHECK(game_wolf_vote(g, ANN, t) == GE_OK);
    CHECK(game_wolf_vote(g, BOB, t) == GE_OK);
}

/* NIGHT -> WITCH, kiem tra nguoi bi can duoc bao cho Phu thuy. */
static void to_witch(Game *g, int bite)
{
    GameReport r;
    step(g, &r);
    CHECK(g->phase == PHASE_WITCH && r.to == PHASE_WITCH);
    CHECK(r.bite == bite && r.ndeaths == 0);
}

/* WITCH -> DAY_ANNOUNCE */
static void to_day(Game *g, GameReport *rep)
{
    step(g, rep);
    CHECK(g->phase == PHASE_DAY_ANNOUNCE && rep->to == PHASE_DAY_ANNOUNCE);
}

static void check_one_death(const Game *g, const GameReport *r, int idx, DeathCause c)
{
    CHECK(r->ndeaths == 1);
    CHECK(r->deaths[0].idx == idx && r->deaths[0].cause == c);
    CHECK(!g->p[idx].alive);
}

static void test_report_init(void)
{
    Game g;
    GameReport r;
    game_init_fixed(&g, 7, N7, R7);
    CHECK(!game_phase_done(&g));       /* ROLE_REVEAL chay het gio */
    step(&g, &r);
    CHECK(r.from == PHASE_ROLE_REVEAL && r.to == PHASE_NIGHT);
    CHECK(r.ndeaths == 0 && r.bite == -1 && r.elder_hit == 0);
    for (int i = 0; i < MAX_PLAYERS; i++) CHECK(r.votes[i] == -2);
    CHECK(r.nominee == -1 && r.hang == 0 && r.spare == 0 && r.hanged == -1);
    CHECK(r.winner == WIN_NONE);
}

static void test_wolf_vote(void)
{
    Game g;
    int x = -1;
    setup7(&g);
    CHECK(game_wolf_vote(&g, ANN, BOB) == GE_BAD_TARGET);
    CHECK(game_wolf_vote(&g, ANN, ANN) == GE_BAD_TARGET);
    CHECK(game_wolf_vote(&g, CID, DAN) == GE_WRONG_ROLE);
    CHECK(game_wolf_vote(&g, ANN, DAN) == GE_OK);
    CHECK(game_wolf_vote(&g, ANN, CID) == GE_OK);   /* doi phieu */
    CHECK(game_wolf_vote(&g, BOB, CID) == GE_OK);
    CHECK(!game_phase_done(&g));
    CHECK(game_see(&g, CID, ANN, &x) == GE_OK);
    CHECK(game_guard(&g, DAN, FAY) == GE_OK);
    CHECK(!game_phase_done(&g));                    /* Soi tien tri chua soi */
    CHECK(game_wolfseer(&g, BOB, CID, &x) == GE_OK);
    CHECK(game_phase_done(&g));
    CHECK(game_wolf_vote(&g, BOB, DAN) == GE_OK);   /* Soi lech phieu */
    CHECK(!game_phase_done(&g));
    CHECK(game_wolf_vote(&g, ANN, DAN) == GE_OK);   /* phieu sau thay phieu truoc */
    CHECK(game_phase_done(&g));
    to_witch(&g, DAN);
}

static void test_wolf_tie(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    CHECK(game_wolf_vote(&g, ANN, CID) == GE_OK);
    CHECK(game_wolf_vote(&g, BOB, DAN) == GE_OK);
    to_witch(&g, -1);
    to_day(&g, &r);
    CHECK(r.ndeaths == 0);

    setup7(&g);                                     /* khong ai bo phieu */
    to_witch(&g, -1);
    to_day(&g, &r);
    CHECK(r.ndeaths == 0);

    setup7(&g);                                     /* 1 phieu la da so */
    CHECK(game_wolf_vote(&g, ANN, CID) == GE_OK);
    to_witch(&g, CID);
}

static void test_seer_results(void)
{
    Game g;
    int x = -1;
    setup7(&g);
    CHECK(game_see(&g, CID, CID, &x) == GE_BAD_TARGET);
    CHECK(game_see(&g, DAN, ANN, &x) == GE_WRONG_ROLE);
    CHECK(x == -1);
    CHECK(game_see(&g, CID, BOB, &x) == GE_OK && x == 1);
    CHECK(game_see(&g, CID, ANN, &x) == GE_ALREADY);
    CHECK(game_wolfseer(&g, BOB, BOB, &x) == GE_BAD_TARGET);
    CHECK(game_wolfseer(&g, ANN, CID, &x) == GE_WRONG_ROLE);
    CHECK(game_wolfseer(&g, BOB, CID, &x) == GE_OK && x == 1);
    CHECK(game_wolfseer(&g, BOB, CID, &x) == GE_ALREADY);

    setup7(&g);
    CHECK(game_see(&g, CID, ANN, &x) == GE_OK && x == 1);
    CHECK(game_wolfseer(&g, BOB, ANN, &x) == GE_OK && x == 0);

    setup7(&g);
    g.p[FAY].alive = 0;
    CHECK(game_see(&g, CID, FAY, &x) == GE_BAD_TARGET);
    CHECK(game_wolfseer(&g, BOB, FAY, &x) == GE_BAD_TARGET);

    setup7(&g);
    g.p[GUS].role = ROLE_IDIOT;                     /* fixture co Ke ngoc */
    CHECK(game_see(&g, CID, GUS, &x) == GE_OK && x == 0);
}

static void test_guard_self(void)
{
    Game g;
    setup7(&g);
    CHECK(game_guard(&g, DAN, DAN) == GE_BAD_TARGET);
    CHECK(game_guard(&g, CID, ANN) == GE_WRONG_ROLE);
    CHECK(game_guard(&g, DAN, CID) == GE_OK);
    CHECK(game_guard(&g, DAN, FAY) == GE_ALREADY);
}

static void test_night_bite_guard(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, CID);
    CHECK(game_guard(&g, DAN, CID) == GE_OK);
    to_witch(&g, CID);
    to_day(&g, &r);
    CHECK(r.ndeaths == 0 && g.p[CID].alive);
}

static void test_night_bite(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    to_day(&g, &r);
    check_one_death(&g, &r, CID, DC_BITTEN);
}

static void test_night_bite_witch_save(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(game_witch_save(&g, CID) == GE_WRONG_ROLE);
    CHECK(game_witch_save(&g, EVE) == GE_OK);
    CHECK(game_witch_save(&g, EVE) == GE_NO_POTION);
    to_day(&g, &r);
    CHECK(r.ndeaths == 0 && g.p[CID].alive);
}

static void test_witch_save_guarded(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, CID);
    CHECK(game_guard(&g, DAN, CID) == GE_OK);
    to_witch(&g, CID);
    CHECK(game_witch_save(&g, EVE) == GE_OK);
    CHECK(game_witch_save(&g, EVE) == GE_NO_POTION);
    to_day(&g, &r);
    CHECK(r.ndeaths == 0 && g.p[CID].alive);
}

static void test_witch_self_save(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, EVE);
    to_witch(&g, EVE);
    CHECK(game_witch_save(&g, EVE) == GE_OK);
    to_day(&g, &r);
    CHECK(r.ndeaths == 0 && g.p[EVE].alive);
}

static void test_witch_no_bite(void)
{
    Game g;
    setup7(&g);
    CHECK(game_wolf_vote(&g, ANN, CID) == GE_OK);
    CHECK(game_wolf_vote(&g, BOB, DAN) == GE_OK);
    to_witch(&g, -1);
    CHECK(!game_phase_done(&g));
    CHECK(game_witch_save(&g, EVE) == GE_NO_BITE);
}

static void test_elder(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, GUS);
    to_witch(&g, GUS);
    to_day(&g, &r);
    CHECK(r.ndeaths == 0 && r.elder_hit == 1);
    CHECK(g.p[GUS].alive && g.p[GUS].elder_lives == 1);

    setup7(&g);                                     /* doc Gia lang con 2 mang */
    to_witch(&g, -1);
    CHECK(game_witch_poison(&g, EVE, GUS) == GE_OK);
    to_day(&g, &r);
    check_one_death(&g, &r, GUS, DC_POISONED);
    CHECK(r.elder_hit == 0);

    setup7(&g);                                     /* vua bi can vua bi doc */
    wolves_bite(&g, GUS);
    to_witch(&g, GUS);
    CHECK(game_witch_poison(&g, EVE, GUS) == GE_OK);
    to_day(&g, &r);
    check_one_death(&g, &r, GUS, DC_POISONED);
    CHECK(r.elder_hit == 0 && g.p[GUS].elder_lives == 2);

    setup7(&g);                                     /* Bao ve chan: khong mat mang */
    wolves_bite(&g, GUS);
    CHECK(game_guard(&g, DAN, GUS) == GE_OK);
    to_witch(&g, GUS);
    to_day(&g, &r);
    CHECK(r.elder_hit == 0 && g.p[GUS].elder_lives == 2);
}

static void test_poison_vs_guard(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    CHECK(game_guard(&g, DAN, CID) == GE_OK);
    to_witch(&g, -1);
    CHECK(game_witch_poison(&g, EVE, CID) == GE_OK);
    to_day(&g, &r);
    check_one_death(&g, &r, CID, DC_POISONED);
}

static void test_both_potions(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(!game_phase_done(&g));
    CHECK(game_witch_save(&g, EVE) == GE_OK);
    CHECK(!game_phase_done(&g));                    /* con binh doc */
    CHECK(game_witch_poison(&g, EVE, ANN) == GE_OK);
    CHECK(game_witch_poison(&g, EVE, FAY) == GE_NO_POTION);
    CHECK(game_phase_done(&g));
    to_day(&g, &r);
    check_one_death(&g, &r, ANN, DC_POISONED);
    CHECK(g.p[CID].alive);
}

static void test_bitten_and_poisoned(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(game_witch_poison(&g, EVE, CID) == GE_OK);
    to_day(&g, &r);
    check_one_death(&g, &r, CID, DC_POISONED);
}

static void test_witch_rules(void)
{
    Game g;
    int x = -1;
    setup7(&g);
    CHECK(game_witch_save(&g, EVE) == GE_WRONG_PHASE);
    CHECK(game_witch_poison(&g, EVE, ANN) == GE_WRONG_PHASE);
    CHECK(game_witch_skip(&g, EVE) == GE_WRONG_PHASE);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(game_see(&g, CID, ANN, &x) == GE_WRONG_PHASE);
    CHECK(game_wolf_vote(&g, ANN, DAN) == GE_WRONG_PHASE);
    CHECK(game_wolfseer(&g, BOB, DAN, &x) == GE_WRONG_PHASE);
    CHECK(game_guard(&g, DAN, CID) == GE_WRONG_PHASE);
    CHECK(game_witch_poison(&g, EVE, EVE) == GE_BAD_TARGET);
    CHECK(game_witch_skip(&g, ANN) == GE_WRONG_ROLE);
    CHECK(game_witch_skip(&g, EVE) == GE_OK);
    CHECK(game_phase_done(&g));
    CHECK(game_witch_save(&g, EVE) == GE_ALREADY);
    CHECK(game_witch_poison(&g, EVE, ANN) == GE_ALREADY);
    CHECK(game_witch_skip(&g, EVE) == GE_ALREADY);
}

/* Moi ham hanh dong dem voi nguoi hanh dong a va muc tieu t. */
static void check_actor_err(Game *g, int a, GameErr want)
{
    int x;
    CHECK(game_wolf_vote(g, a, CID) == want);
    CHECK(game_wolfseer(g, a, CID, &x) == want);
    CHECK(game_see(g, a, ANN, &x) == want);
    CHECK(game_guard(g, a, CID) == want);
    CHECK(game_witch_save(g, a) == want);
    CHECK(game_witch_poison(g, a, CID) == want);
    CHECK(game_witch_skip(g, a) == want);
}

static void test_bad_indices(void)
{
    static const int bad[] = { -1, 7, 99 };
    Game g;
    int x;
    setup7(&g);
    for (int k = 0; k < 3; k++) {
        check_actor_err(&g, bad[k], GE_NOT_IN_GAME);
        CHECK(game_wolf_vote(&g, ANN, bad[k]) == GE_BAD_TARGET);
        CHECK(game_wolfseer(&g, BOB, bad[k], &x) == GE_BAD_TARGET);
        CHECK(game_see(&g, CID, bad[k], &x) == GE_BAD_TARGET);
        CHECK(game_guard(&g, DAN, bad[k]) == GE_BAD_TARGET);
    }
    for (int i = 0; i < 7; i++) {                   /* chet: GE_DEAD truoc sai vai */
        g.p[i].alive = 0;
        check_actor_err(&g, i, GE_DEAD);
        g.p[i].alive = 1;
    }
    to_witch(&g, -1);
    for (int k = 0; k < 3; k++)
        CHECK(game_witch_poison(&g, EVE, bad[k]) == GE_BAD_TARGET);
    g.p[CID].alive = 0;
    CHECK(game_witch_poison(&g, EVE, CID) == GE_BAD_TARGET);
}

static void test_witch_dead_skip(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    g.p[EVE].alive = 0;
    wolves_bite(&g, CID);
    to_day(&g, &r);
    CHECK(r.from == PHASE_NIGHT && r.bite == -1);
    check_one_death(&g, &r, CID, DC_BITTEN);
}

/* Trang thai noi bo Task 3 dung: Tho san cho ban, pha sau HUNTER, bao ve dem truoc. */
static void test_night_records(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    CHECK(g.hunter == -1 && g.guard_prev == -1);
    wolves_bite(&g, FAY);
    CHECK(game_guard(&g, DAN, CID) == GE_OK);
    to_witch(&g, FAY);
    to_day(&g, &r);
    CHECK(g.hunter == FAY && g.after_hunter == PHASE_DISCUSS);
    CHECK(g.guard_prev == CID);

    setup7(&g);
    to_witch(&g, -1);
    to_day(&g, &r);
    CHECK(g.hunter == -1 && g.guard_prev == -1);

    setup7(&g);                                     /* Tho san da roi van */
    wolves_bite(&g, FAY);
    g.p[FAY].quit = 1;
    to_witch(&g, FAY);
    to_day(&g, &r);
    CHECK(g.hunter == -1);
}

/* ---- Task 3: ban ngay, tho san, roi van, trinh tu pha, chat ---- */
/* Ket thuc pha cho toi khi gap pha muon co. */
static void go_to(Game *g, GamePhase ph)
{
    GameReport r;
    for (int i = 0; i < 12 && g->phase != ph; i++) step(g, &r);
    CHECK(g->phase == ph);
}

static void next_night(Game *g)
{
    GameReport r;
    step(g, &r);
    go_to(g, PHASE_NIGHT);
}

static void quit(Game *g, int a, GameReport *rep)
{
    memset(rep, 0x5a, sizeof *rep);
    game_quit(g, a, rep);
    CHECK(rep->to == g->phase && rep->winner == g->winner);
}

/* Toi NOMINATE, 3 nguoi (khac t) bau t, roi DEFENSE. */
static void to_defense(Game *g, int t)
{
    go_to(g, PHASE_NOMINATE);
    int k = 0;
    for (int i = 0; i < g->n && k < 3; i++)
        if (i != t && g->p[i].alive) { CHECK(game_nominate(g, i, t) == GE_OK); k++; }
    go_to(g, PHASE_DEFENSE);
    CHECK(g->nominee == t);
}

/* Treo t: moi nguoi con song khac deu chon TREO, roi ket thuc pha. */
static void hang(Game *g, int t, GameReport *rep)
{
    to_defense(g, t);
    go_to(g, PHASE_FINAL_VOTE);
    for (int i = 0; i < g->n; i++)
        if (i != t && g->p[i].alive) CHECK(game_final(g, i, FV_HANG) == GE_OK);
    step(g, rep);
}

static void test_guard_rules(void)
{
    Game g;
    setup7(&g);
    CHECK(game_guard(&g, DAN, CID) == GE_OK);
    next_night(&g);
    CHECK(game_guard(&g, DAN, CID) == GE_BAD_TARGET);
    CHECK(game_guard(&g, DAN, EVE) == GE_OK);
    next_night(&g);
    next_night(&g);                                 /* dem 3 khong chon ai */
    CHECK(g.day == 4);
    CHECK(game_guard(&g, DAN, EVE) == GE_OK);
}

static void test_witch_save_once(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(game_witch_save(&g, EVE) == GE_OK);
    next_night(&g);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(game_witch_save(&g, EVE) == GE_NO_POTION);
    to_day(&g, &r);
    check_one_death(&g, &r, CID, DC_BITTEN);
}

static void test_witch_poison_once(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    to_witch(&g, -1);
    CHECK(game_witch_poison(&g, EVE, GUS) == GE_OK);
    next_night(&g);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(game_witch_poison(&g, EVE, DAN) == GE_NO_POTION);
    next_night(&g);
    CHECK(game_wolf_vote(&g, ANN, DAN) == GE_OK);   /* hoa phieu */
    CHECK(game_wolf_vote(&g, BOB, EVE) == GE_OK);
    CHECK(game_witch_save(&g, EVE) == GE_WRONG_PHASE);
    to_witch(&g, -1);              /* het binh doc, khong ai bi can: van co WITCH */
    CHECK(!game_phase_done(&g));
    CHECK(game_witch_skip(&g, EVE) == GE_OK);
    CHECK(game_phase_done(&g));
    to_day(&g, &r);
    CHECK(r.ndeaths == 0);
}

/* Het ca 2 binh van co pha WITCH (khong lo binh); chi xong khi SKIP hoac het gio. */
static void test_witch_empty_has_phase(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(game_witch_save(&g, EVE) == GE_OK);
    CHECK(game_witch_poison(&g, EVE, GUS) == GE_OK);
    CHECK(game_phase_done(&g));
    next_night(&g);
    wolves_bite(&g, DAN);
    to_witch(&g, DAN);
    CHECK(!game_phase_done(&g));
    CHECK(game_witch_save(&g, EVE) == GE_NO_POTION);
    CHECK(game_witch_poison(&g, EVE, ANN) == GE_NO_POTION);
    CHECK(!game_phase_done(&g));
    CHECK(game_witch_skip(&g, EVE) == GE_OK);
    CHECK(game_phase_done(&g));
    to_day(&g, &r);
    check_one_death(&g, &r, DAN, DC_BITTEN);
}

/* Hanh dong dem nay va khong con gi dung duoc thi xong ngay. */
static void test_witch_done_after_action(void)
{
    Game g;
    setup7(&g);                                     /* doc, khong ai bi can */
    to_witch(&g, -1);
    CHECK(!game_phase_done(&g));
    CHECK(game_witch_poison(&g, EVE, GUS) == GE_OK);
    CHECK(game_phase_done(&g));
    next_night(&g);                                 /* cuu, binh doc da dung */
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(!game_phase_done(&g));
    CHECK(game_witch_save(&g, EVE) == GE_OK);
    CHECK(game_phase_done(&g));
}

static void test_elder_twice(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, GUS);
    next_night(&g);
    CHECK(g.p[GUS].alive && g.p[GUS].elder_lives == 1);
    wolves_bite(&g, GUS);
    to_witch(&g, GUS);
    to_day(&g, &r);
    check_one_death(&g, &r, GUS, DC_BITTEN);
    CHECK(r.elder_hit == 0);
}

static void test_tally_quit(void)
{
    Game g;
    GameReport r;
    setup7(&g);                                     /* Soi da bo phieu roi van */
    CHECK(game_wolf_vote(&g, ANN, CID) == GE_OK);
    CHECK(game_wolf_vote(&g, BOB, DAN) == GE_OK);
    quit(&g, BOB, &r);
    to_witch(&g, CID);

    setup7(&g);                                     /* muc tieu roi van */
    CHECK(game_wolf_vote(&g, ANN, CID) == GE_OK);
    CHECK(game_wolf_vote(&g, BOB, DAN) == GE_OK);
    quit(&g, CID, &r);
    to_witch(&g, DAN);

    setup7(&g);
    wolves_bite(&g, CID);
    quit(&g, CID, &r);
    CHECK(!game_phase_done(&g));
    to_witch(&g, -1);
}

static void test_bite_victim_quit(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    quit(&g, CID, &r);
    CHECK(game_witch_save(&g, EVE) == GE_NO_BITE);
    to_day(&g, &r);
    CHECK(r.ndeaths == 0);
    next_night(&g);
    wolves_bite(&g, DAN);
    to_witch(&g, DAN);
    CHECK(game_witch_save(&g, EVE) == GE_OK);       /* binh van con */
}

static void test_phase_sequence(void)
{
    static const GamePhase want[] = {
        PHASE_ROLE_REVEAL, PHASE_NIGHT, PHASE_WITCH, PHASE_DAY_ANNOUNCE,
        PHASE_DISCUSS, PHASE_NOMINATE, PHASE_NIGHT,
    };
    Game g;
    GameReport r;
    game_init_fixed(&g, 7, N7, R7);
    for (int i = 0; i + 1 < (int)(sizeof want / sizeof want[0]); i++) {
        CHECK(g.phase == want[i]);
        if (want[i] == PHASE_ROLE_REVEAL || want[i] == PHASE_DAY_ANNOUNCE
            || want[i] == PHASE_DISCUSS)
            CHECK(!game_phase_done(&g));
        step(&g, &r);
        CHECK(r.from == want[i] && r.to == want[i + 1] && r.ndeaths == 0);
        CHECK(r.winner == WIN_NONE);
    }
    CHECK(g.day == 2);
}

static void test_nominate(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    CHECK(game_nominate(&g, ANN, CID) == GE_WRONG_PHASE);
    go_to(&g, PHASE_NOMINATE);                      /* 2 - 2 */
    CHECK(game_nominate(&g, -1, CID) == GE_NOT_IN_GAME);
    CHECK(game_nominate(&g, 7, CID) == GE_NOT_IN_GAME);
    CHECK(game_nominate(&g, ANN, ANN) == GE_BAD_TARGET);
    CHECK(game_nominate(&g, ANN, 7) == GE_BAD_TARGET);
    CHECK(game_nominate(&g, ANN, 99) == GE_BAD_TARGET);
    CHECK(game_nominate(&g, ANN, -2) == GE_BAD_TARGET);
    CHECK(game_nominate(&g, ANN, CID) == GE_OK);
    CHECK(game_nominate(&g, ANN, DAN) == GE_ALREADY);
    CHECK(game_nominate(&g, BOB, CID) == GE_OK);
    CHECK(game_nominate(&g, CID, DAN) == GE_OK);
    CHECK(game_nominate(&g, EVE, DAN) == GE_OK);
    CHECK(!game_phase_done(&g));
    step(&g, &r);
    CHECK(r.nominee == -1 && r.to == PHASE_NIGHT && g.nominee == -1);

    go_to(&g, PHASE_NOMINATE);                      /* tat ca bo qua */
    for (int i = 0; i < 7; i++) CHECK(game_nominate(&g, i, -1) == GE_OK);
    CHECK(game_phase_done(&g));
    step(&g, &r);
    CHECK(r.nominee == -1 && r.to == PHASE_NIGHT);
    for (int i = 0; i < 7; i++) CHECK(r.votes[i] == -1);

    go_to(&g, PHASE_NOMINATE);                      /* phieu cu da xoa */
    g.p[GUS].alive = 0;
    CHECK(game_nominate(&g, GUS, CID) == GE_DEAD);
    CHECK(game_nominate(&g, ANN, GUS) == GE_BAD_TARGET);
    CHECK(game_nominate(&g, ANN, CID) == GE_OK);
    CHECK(game_nominate(&g, BOB, CID) == GE_OK);
    CHECK(game_nominate(&g, DAN, CID) == GE_OK);
    CHECK(game_nominate(&g, CID, DAN) == GE_OK);
    CHECK(game_nominate(&g, EVE, -1) == GE_OK);
    CHECK(!game_phase_done(&g));                    /* fay chua bau */
    step(&g, &r);
    CHECK(r.nominee == CID && g.nominee == CID && r.to == PHASE_DEFENSE);
    CHECK(r.votes[ANN] == CID && r.votes[BOB] == CID && r.votes[CID] == DAN);
    CHECK(r.votes[DAN] == CID && r.votes[EVE] == -1);
    CHECK(r.votes[FAY] == -2 && r.votes[GUS] == -2 && r.ndeaths == 0);
}

static void test_nominate_quit(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    go_to(&g, PHASE_NOMINATE);
    CHECK(game_nominate(&g, ANN, CID) == GE_OK);    /* nguoi bau roi van */
    CHECK(game_nominate(&g, DAN, CID) == GE_OK);
    CHECK(game_nominate(&g, EVE, FAY) == GE_OK);    /* muc tieu roi van */
    CHECK(game_nominate(&g, GUS, FAY) == GE_OK);
    CHECK(game_nominate(&g, CID, FAY) == GE_OK);
    quit(&g, ANN, &r);
    quit(&g, FAY, &r);
    CHECK(!game_phase_done(&g));                    /* bob chua bau */
    CHECK(game_nominate(&g, BOB, -1) == GE_OK);
    CHECK(game_phase_done(&g));
    step(&g, &r);
    CHECK(r.votes[ANN] == -2 && r.votes[CID] == FAY);
    CHECK(r.nominee == CID);                        /* 1 phieu (dan) */
}

static void test_final_vote(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    to_defense(&g, CID);
    CHECK(game_final(&g, ANN, FV_HANG) == GE_WRONG_PHASE);
    CHECK(!game_phase_done(&g));
    go_to(&g, PHASE_FINAL_VOTE);
    CHECK(game_final(&g, -1, FV_HANG) == GE_NOT_IN_GAME);
    CHECK(game_final(&g, 99, FV_HANG) == GE_NOT_IN_GAME);
    CHECK(game_final(&g, CID, FV_HANG) == GE_WRONG_ROLE);
    CHECK(game_final(&g, ANN, FV_NONE) == GE_BAD_TARGET);
    CHECK(game_final(&g, ANN, 3) == GE_BAD_TARGET);
    CHECK(game_final(&g, ANN, FV_HANG) == GE_OK);
    CHECK(game_final(&g, ANN, FV_SPARE) == GE_ALREADY);
    CHECK(game_final(&g, BOB, FV_HANG) == GE_OK);
    CHECK(game_final(&g, DAN, FV_SPARE) == GE_OK);
    CHECK(game_final(&g, EVE, FV_SPARE) == GE_OK);
    CHECK(!game_phase_done(&g));
    step(&g, &r);                                   /* 2 - 2: tha */
    CHECK(r.hang == 2 && r.spare == 2 && r.hanged == -1);
    CHECK(r.to == PHASE_NIGHT && r.ndeaths == 0 && g.p[CID].alive);
    CHECK(r.votes[ANN] == FV_HANG && r.votes[DAN] == FV_SPARE);
    CHECK(r.votes[CID] == FV_NONE && r.votes[FAY] == FV_NONE);

    to_defense(&g, CID);
    go_to(&g, PHASE_FINAL_VOTE);
    step(&g, &r);                                   /* khong ai bo phieu */
    CHECK(r.hang == 0 && r.spare == 0 && r.hanged == -1 && g.p[CID].alive);

    to_defense(&g, CID);
    go_to(&g, PHASE_FINAL_VOTE);
    CHECK(game_final(&g, ANN, FV_HANG) == GE_OK);   /* 3 - 1 */
    CHECK(game_final(&g, BOB, FV_HANG) == GE_OK);
    CHECK(game_final(&g, DAN, FV_HANG) == GE_OK);
    CHECK(game_final(&g, EVE, FV_SPARE) == GE_OK);
    CHECK(game_final(&g, FAY, FV_SPARE) == GE_OK);
    CHECK(game_final(&g, GUS, FV_HANG) == GE_OK);
    CHECK(game_phase_done(&g));
    quit(&g, FAY, &r);                              /* phieu cua fay bi bo */
    step(&g, &r);
    CHECK(r.hang == 4 && r.spare == 1 && r.hanged == CID);
    check_one_death(&g, &r, CID, DC_HANGED);
    CHECK(r.to == PHASE_NIGHT);
}

static void test_idiot_hanged(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    g.p[GUS].role = ROLE_IDIOT;
    g.p[GUS].elder_lives = 0;
    hang(&g, GUS, &r);
    CHECK(r.to == PHASE_ENDED && g.phase == PHASE_ENDED);
    CHECK(r.winner == WIN_IDIOT && g.winner == WIN_IDIOT && r.hanged == GUS);
    CHECK(game_check_win(&g) == WIN_IDIOT);

    setup7(&g);                                     /* Soi >= Dan cung luc */
    g.p[GUS].role = ROLE_IDIOT;
    g.p[GUS].elder_lives = 0;
    quit(&g, CID, &r);
    quit(&g, DAN, &r);
    CHECK(g.phase == PHASE_NIGHT);
    hang(&g, GUS, &r);
    CHECK(r.winner == WIN_IDIOT && g.phase == PHASE_ENDED);
}

static void test_idiot_other_death(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    g.p[GUS].role = ROLE_IDIOT;
    g.p[GUS].elder_lives = 0;
    wolves_bite(&g, GUS);
    to_witch(&g, GUS);
    to_day(&g, &r);
    check_one_death(&g, &r, GUS, DC_BITTEN);
    step(&g, &r);
    CHECK(r.to == PHASE_DISCUSS && g.winner == WIN_NONE);

    setup7(&g);
    g.p[GUS].role = ROLE_IDIOT;
    g.p[GUS].elder_lives = 0;
    wolves_bite(&g, FAY);
    go_to(&g, PHASE_HUNTER);
    CHECK(game_shoot(&g, FAY, GUS) == GE_OK);
    step(&g, &r);
    check_one_death(&g, &r, GUS, DC_SHOT);
    CHECK(r.to == PHASE_DISCUSS && g.winner == WIN_NONE);
}

static void test_hunter_poisoned(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    to_witch(&g, -1);
    CHECK(game_witch_poison(&g, EVE, FAY) == GE_OK);
    to_day(&g, &r);
    CHECK(game_shoot(&g, FAY, ANN) == GE_WRONG_PHASE);
    step(&g, &r);
    CHECK(r.from == PHASE_DAY_ANNOUNCE && r.to == PHASE_HUNTER);
    CHECK(!game_phase_done(&g));
    quit(&g, GUS, &r);
    CHECK(game_shoot(&g, -1, ANN) == GE_NOT_IN_GAME);
    CHECK(game_shoot(&g, 99, ANN) == GE_NOT_IN_GAME);
    CHECK(game_shoot(&g, ANN, BOB) == GE_WRONG_ROLE);
    CHECK(game_shoot(&g, GUS, BOB) == GE_WRONG_ROLE);
    CHECK(game_shoot(&g, FAY, FAY) == GE_BAD_TARGET);
    CHECK(game_shoot(&g, FAY, GUS) == GE_BAD_TARGET);
    CHECK(game_shoot(&g, FAY, -1) == GE_BAD_TARGET);
    CHECK(game_shoot(&g, FAY, 7) == GE_BAD_TARGET);
    CHECK(game_shoot(&g, FAY, ANN) == GE_OK);
    CHECK(game_shoot(&g, FAY, CID) == GE_ALREADY);
    CHECK(game_phase_done(&g) && g.p[ANN].alive);   /* ap dung khi roi pha */
    step(&g, &r);
    check_one_death(&g, &r, ANN, DC_SHOT);
    CHECK(r.from == PHASE_HUNTER && r.to == PHASE_DISCUSS);

    setup7(&g);                                     /* het gio khong ban */
    to_witch(&g, -1);
    CHECK(game_witch_poison(&g, EVE, FAY) == GE_OK);
    go_to(&g, PHASE_HUNTER);
    step(&g, &r);
    CHECK(r.ndeaths == 0 && r.to == PHASE_DISCUSS);
}

static void test_hunter_hanged(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    hang(&g, FAY, &r);
    CHECK(r.to == PHASE_HUNTER && r.hanged == FAY);
    check_one_death(&g, &r, FAY, DC_HANGED);
    CHECK(game_shoot(&g, FAY, CID) == GE_OK);
    step(&g, &r);
    check_one_death(&g, &r, CID, DC_SHOT);
    CHECK(r.to == PHASE_NIGHT && g.day == 2);
}

/* 2 Soi, Tho san cid, fay va gus roi van tu dau. */
static void test_accessors(void)
{
    Game g;
    GameReport r;
    int save = -7, poison = -7;
    setup7(&g);
    game_witch_potions(&g, &save, &poison);
    CHECK(save == 1 && poison == 1);
    CHECK(game_pending_hunter(&g) == -1);
    wolves_bite(&g, CID);
    to_witch(&g, CID);
    CHECK(game_witch_save(&g, EVE) == GE_OK);
    game_witch_potions(&g, &save, &poison);
    CHECK(save == 0 && poison == 1);
    CHECK(game_witch_poison(&g, EVE, ANN) == GE_OK);
    game_witch_potions(&g, &save, &poison);
    CHECK(save == 0 && poison == 0);

    setup7(&g);
    hang(&g, FAY, &r);
    CHECK(g.phase == PHASE_HUNTER && game_pending_hunter(&g) == FAY);
    step(&g, &r);
    CHECK(game_pending_hunter(&g) == -1);
}

static void setup_parity(Game *g)
{
    static const Role roles[7] = { ROLE_WOLF, ROLE_WOLF, ROLE_HUNTER, ROLE_VILLAGER,
                                   ROLE_VILLAGER, ROLE_VILLAGER, ROLE_VILLAGER };
    GameReport r;
    game_init_fixed(g, 7, N7, roles);
    quit(g, FAY, &r);
    quit(g, GUS, &r);
    CHECK(g->phase == PHASE_ROLE_REVEAL);
    step(g, &r);
    wolves_bite(g, CID);
    to_day(g, &r);
    CHECK(game_check_win(g) == WIN_WOLVES);
}

static void test_hunter_night_parity(void)
{
    Game g;
    GameReport r;
    setup_parity(&g);
    step(&g, &r);
    CHECK(r.to == PHASE_HUNTER && g.winner == WIN_NONE);
    CHECK(game_shoot(&g, CID, ANN) == GE_OK);
    step(&g, &r);
    CHECK(r.to == PHASE_DISCUSS && g.winner == WIN_NONE);

    setup_parity(&g);
    step(&g, &r);
    step(&g, &r);
    CHECK(r.to == PHASE_ENDED && r.winner == WIN_WOLVES);

    setup_parity(&g);              /* roi van truoc HUNTER: Tho san van duoc ban */
    quit(&g, DAN, &r);
    CHECK(g.phase == PHASE_DAY_ANNOUNCE && g.winner == WIN_NONE);
    step(&g, &r);
    CHECK(r.to == PHASE_HUNTER);
    step(&g, &r);
    CHECK(r.to == PHASE_ENDED && r.winner == WIN_WOLVES);

    static const Role one[5] = { ROLE_WOLF, ROLE_HUNTER, ROLE_VILLAGER,
                                 ROLE_VILLAGER, ROLE_VILLAGER };
    game_init_fixed(&g, 5, N7, one);
    step(&g, &r);
    CHECK(game_wolf_vote(&g, 0, 1) == GE_OK);
    go_to(&g, PHASE_HUNTER);
    CHECK(game_shoot(&g, 1, 0) == GE_OK);
    step(&g, &r);
    CHECK(r.to == PHASE_ENDED && r.winner == WIN_VILLAGE);

    setup7(&g);                                     /* vua bi can vua bi doc */
    wolves_bite(&g, FAY);
    to_witch(&g, FAY);
    CHECK(game_witch_poison(&g, EVE, FAY) == GE_OK);
    to_day(&g, &r);
    check_one_death(&g, &r, FAY, DC_POISONED);
    step(&g, &r);
    CHECK(r.to == PHASE_HUNTER);
    step(&g, &r);
    CHECK(r.to == PHASE_DISCUSS && g.hunter == -1);
}

static void test_quit_nominee(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    to_defense(&g, CID);
    quit(&g, CID, &r);
    check_one_death(&g, &r, CID, DC_QUIT);
    CHECK(g.p[CID].quit && r.from == PHASE_DEFENSE && r.to == PHASE_DEFENSE);
    CHECK(game_phase_done(&g));
    step(&g, &r);
    CHECK(r.to == PHASE_NIGHT && r.ndeaths == 0 && r.hanged == -1);

    to_defense(&g, DAN);
    go_to(&g, PHASE_FINAL_VOTE);
    CHECK(game_final(&g, ANN, FV_HANG) == GE_OK);
    quit(&g, DAN, &r);
    CHECK(game_phase_done(&g));
    CHECK(game_final(&g, BOB, FV_HANG) == GE_BAD_TARGET);
    step(&g, &r);
    CHECK(r.to == PHASE_NIGHT && r.ndeaths == 0 && r.hanged == -1);
}

static void test_quit_hunter_and_dead(void)
{
    Game g;
    GameReport r;
    for (int shot = 0; shot < 2; shot++) {          /* roi truoc / sau khi ban */
        setup7(&g);
        wolves_bite(&g, FAY);
        go_to(&g, PHASE_HUNTER);
        if (shot) CHECK(game_shoot(&g, FAY, CID) == GE_OK);
        quit(&g, FAY, &r);
        CHECK(g.p[FAY].quit && r.ndeaths == 0);
        CHECK(game_phase_done(&g));
        CHECK(game_shoot(&g, FAY, DAN) == GE_WRONG_ROLE);
        step(&g, &r);
        CHECK(r.ndeaths == 0 && r.to == PHASE_DISCUSS && g.p[CID].alive);
    }

    setup7(&g);                                     /* roi van truoc pha HUNTER */
    wolves_bite(&g, FAY);
    to_witch(&g, FAY);
    to_day(&g, &r);
    quit(&g, FAY, &r);
    step(&g, &r);
    CHECK(r.to == PHASE_DISCUSS);

    quit(&g, FAY, &r);                              /* roi lan 2, chi so sai */
    CHECK(r.ndeaths == 0);
    quit(&g, -1, &r);
    CHECK(r.ndeaths == 0);
    quit(&g, 99, &r);
    CHECK(r.ndeaths == 0 && r.from == PHASE_DISCUSS && r.to == PHASE_DISCUSS);
}

static void test_quit_win(void)
{
    Game g;
    GameReport r;
    setup7(&g);
    quit(&g, BOB, &r);
    CHECK(r.to == PHASE_NIGHT);
    quit(&g, ANN, &r);
    check_one_death(&g, &r, ANN, DC_QUIT);
    CHECK(r.to == PHASE_ENDED && r.winner == WIN_VILLAGE);

    setup7(&g);                        /* trong HUNTER: xet khi roi pha */
    wolves_bite(&g, FAY);
    go_to(&g, PHASE_HUNTER);
    quit(&g, ANN, &r);
    quit(&g, BOB, &r);
    CHECK(r.to == PHASE_HUNTER && r.winner == WIN_NONE);
    step(&g, &r);
    CHECK(r.to == PHASE_ENDED && r.winner == WIN_VILLAGE);
}

/* wolves Soi, idiots Ke ngoc, villagers Dan con song. */
static Winner win_of(int wolves, int idiots, int villagers)
{
    Role roles[MAX_PLAYERS];
    Game g;
    int n = 0;
    for (int i = 0; i < wolves; i++) roles[n++] = ROLE_WOLF;
    for (int i = 0; i < idiots; i++) roles[n++] = ROLE_IDIOT;
    for (int i = 0; i < villagers; i++) roles[n++] = ROLE_VILLAGER;
    game_init_fixed(&g, n, NAMES, roles);
    return game_check_win(&g);
}

static void test_win_order(void)
{
    CHECK(win_of(0, 0, 3) == WIN_VILLAGE);
    CHECK(win_of(1, 0, 1) == WIN_WOLVES);
    CHECK(win_of(1, 1, 0) == WIN_WOLVES);
    CHECK(win_of(1, 0, 2) == WIN_NONE);
    CHECK(win_of(0, 0, 0) == WIN_VILLAGE);          /* tat ca chet */

    static const Role roles[3] = { ROLE_WOLF, ROLE_WITCH, ROLE_VILLAGER };
    Game g;
    GameReport r;
    game_init_fixed(&g, 3, N7, roles);
    step(&g, &r);
    CHECK(game_wolf_vote(&g, 0, 2) == GE_OK);
    to_witch(&g, 2);
    CHECK(game_witch_poison(&g, 1, 0) == GE_OK);
    to_day(&g, &r);
    CHECK(r.ndeaths == 2);
    step(&g, &r);
    CHECK(r.to == PHASE_ENDED && r.winner == WIN_VILLAGE);
}

static void test_chat_channel(void)
{
    Game g;
    GameReport r;
    game_init_fixed(&g, 7, N7, R7);
    CHECK(game_chat_channel(&g, ANN) == CH_WOLF);   /* ROLE_REVEAL */
    CHECK(game_chat_channel(&g, CID) == CH_NONE);
    step(&g, &r);
    CHECK(game_chat_channel(&g, ANN) == CH_WOLF);
    CHECK(game_chat_channel(&g, BOB) == CH_WOLF);
    for (int i = CID; i <= GUS; i++) CHECK(game_chat_channel(&g, i) == CH_NONE);
    CHECK(game_chat_channel(&g, -1) == CH_NONE);
    CHECK(game_chat_channel(&g, 7) == CH_NONE);
    wolves_bite(&g, GUS);
    step(&g, &r);
    CHECK(g.phase == PHASE_WITCH);
    CHECK(game_chat_channel(&g, BOB) == CH_WOLF);
    CHECK(game_chat_channel(&g, EVE) == CH_NONE);
    quit(&g, CID, &r);                              /* cid: nguoi chet */
    CHECK(game_chat_channel(&g, CID) == CH_DEAD);

    static const GamePhase open[] = {
        PHASE_DAY_ANNOUNCE, PHASE_DISCUSS, PHASE_NOMINATE,
    };
    for (int i = 0; i < 3; i++) {
        go_to(&g, open[i]);
        CHECK(game_chat_channel(&g, ANN) == CH_PUBLIC);
        CHECK(game_chat_channel(&g, DAN) == CH_PUBLIC);
        CHECK(game_chat_channel(&g, CID) == CH_DEAD);
    }
    to_defense(&g, DAN);
    CHECK(game_chat_channel(&g, DAN) == CH_PUBLIC);
    CHECK(game_chat_channel(&g, ANN) == CH_NONE);
    CHECK(game_chat_channel(&g, EVE) == CH_NONE);
    CHECK(game_chat_channel(&g, CID) == CH_DEAD);
    go_to(&g, PHASE_FINAL_VOTE);
    CHECK(game_chat_channel(&g, ANN) == CH_PUBLIC);
    CHECK(game_chat_channel(&g, CID) == CH_DEAD);

    setup7(&g);
    hang(&g, FAY, &r);
    CHECK(g.phase == PHASE_HUNTER);
    CHECK(game_chat_channel(&g, ANN) == CH_PUBLIC);
    CHECK(game_chat_channel(&g, FAY) == CH_DEAD);
}

static void test_ended_noop(void)
{
    Game g;
    GameReport r;
    int x = -1;
    setup7(&g);
    quit(&g, ANN, &r);
    quit(&g, BOB, &r);
    CHECK(g.phase == PHASE_ENDED && game_phase_done(&g));
    CHECK(game_wolf_vote(&g, ANN, CID) == GE_DEAD);
    CHECK(game_wolfseer(&g, CID, DAN, &x) == GE_WRONG_PHASE);
    CHECK(game_see(&g, CID, DAN, &x) == GE_WRONG_PHASE);
    CHECK(game_guard(&g, DAN, CID) == GE_WRONG_PHASE);
    CHECK(game_witch_save(&g, EVE) == GE_WRONG_PHASE);
    CHECK(game_witch_poison(&g, EVE, CID) == GE_WRONG_PHASE);
    CHECK(game_witch_skip(&g, EVE) == GE_WRONG_PHASE);
    CHECK(game_nominate(&g, CID, DAN) == GE_WRONG_PHASE);
    CHECK(game_final(&g, CID, FV_HANG) == GE_WRONG_PHASE);
    CHECK(game_shoot(&g, FAY, CID) == GE_WRONG_PHASE);
    CHECK(game_chat_channel(&g, CID) == CH_NONE);
    CHECK(game_chat_channel(&g, ANN) == CH_DEAD);
    quit(&g, CID, &r);                              /* van da xong: bo qua */
    CHECK(r.ndeaths == 0 && g.p[CID].alive && !g.p[CID].quit);
    step(&g, &r);
    CHECK(r.from == PHASE_ENDED && r.to == PHASE_ENDED && r.ndeaths == 0);
    CHECK(g.phase == PHASE_ENDED && r.winner == WIN_VILLAGE);
}

/* (b) Khong con ai de ban thi HUNTER xong ngay. */
static void test_hunter_no_target(void)
{
    static const Role roles[3] = { ROLE_WOLF, ROLE_HUNTER, ROLE_WITCH };
    Game g;
    GameReport r;
    for (int witch_leaves = 0; witch_leaves < 2; witch_leaves++) {
        game_init_fixed(&g, 3, N7, roles);
        step(&g, &r);
        CHECK(game_wolf_vote(&g, 0, 1) == GE_OK);
        to_witch(&g, 1);
        CHECK(game_witch_poison(&g, 2, 0) == GE_OK);
        to_day(&g, &r);
        CHECK(r.ndeaths == 2);
        if (witch_leaves) quit(&g, 2, &r);
        step(&g, &r);
        CHECK(r.to == PHASE_HUNTER);
        CHECK(game_phase_done(&g) == witch_leaves);
        step(&g, &r);
        CHECK(r.ndeaths == 0 && r.to == PHASE_ENDED && r.winner == WIN_VILLAGE);
    }
}

/* ---- Task 4: tinh diem, van tron ---- */
static void test_score_floor(void)
{
    CHECK(game_new_score(0, 0) == 0);
    CHECK(game_new_score(1, 0) == 0);
    CHECK(game_new_score(5, 0) == 4);
    CHECK(game_new_score(0, 1) == 3);
    CHECK(game_new_score(7, 1) == 10);
}

/* won[i] viet tay theo thu tu ghe. */
static void check_won(const Game *g, const int won[])
{
    for (int i = 0; i < g->n; i++) CHECK(game_player_won(g, i) == won[i]);
    CHECK(game_player_won(g, -1) == 0);
    CHECK(game_player_won(g, g->n) == 0);
    CHECK(game_player_won(g, 99) == 0);
}

static void test_player_won(void)
{
    static const Role roles[7] = { ROLE_WOLF, ROLE_WOLFSEER, ROLE_SEER, ROLE_HUNTER,
                                   ROLE_IDIOT, ROLE_VILLAGER, ROLE_VILLAGER };
    static const int none[7]    = { 0, 0, 0, 0, 0, 0, 0 };
    static const int village[7] = { 0, 0, 1, 1, 0, 0, 1 };
    static const int wolves[7]  = { 1, 1, 0, 0, 0, 0, 0 };
    static const int idiot[7]   = { 0, 0, 0, 0, 1, 0, 0 };
    Game g;

    game_init_fixed(&g, 7, N7, roles);              /* chua ket thuc */
    check_won(&g, none);

    g.p[0].alive = g.p[1].alive = 0;
    g.p[2].alive = g.p[3].alive = 0;                /* Tien tri, Tho san da chet */
    g.p[5].alive = 0;
    g.p[5].quit = 1;                                /* Dan lang roi van */
    g.phase = PHASE_ENDED;
    g.winner = WIN_VILLAGE;
    check_won(&g, village);

    game_init_fixed(&g, 7, N7, roles);              /* Soi da chet van thang */
    g.p[0].alive = 0;
    g.phase = PHASE_ENDED;
    g.winner = WIN_WOLVES;
    check_won(&g, wolves);
    g.p[0].quit = 1;                                /* Soi roi van thi thua */
    CHECK(game_player_won(&g, 0) == 0 && game_player_won(&g, 1) == 1);

    game_init_fixed(&g, 7, N7, roles);
    g.p[4].alive = 0;
    g.phase = PHASE_ENDED;
    g.winner = WIN_IDIOT;
    check_won(&g, idiot);
}

static const Role R5[5] = { ROLE_WOLF, ROLE_SEER, ROLE_GUARD,
                            ROLE_VILLAGER, ROLE_VILLAGER };

static void step_to(Game *g, GameReport *r, GamePhase from, GamePhase to)
{
    step(g, r);
    CHECK(r->from == from && r->to == to && g->phase == to);
    CHECK(r->winner == g->winner);
}

static void test_full_game_village(void)
{
    static const int won[5] = { 0, 1, 1, 1, 1 };
    Game g;
    GameReport r;
    int x = -1;
    game_init_fixed(&g, 5, N7, R5);
    step_to(&g, &r, PHASE_ROLE_REVEAL, PHASE_NIGHT);
    CHECK(g.day == 1 && r.ndeaths == 0);

    CHECK(game_wolf_vote(&g, 0, 3) == GE_OK);
    CHECK(game_see(&g, 1, 0, &x) == GE_OK && x == 1);
    CHECK(game_guard(&g, 2, 3) == GE_OK);
    CHECK(game_phase_done(&g));
    step_to(&g, &r, PHASE_NIGHT, PHASE_DAY_ANNOUNCE);
    CHECK(r.ndeaths == 0 && g.p[3].alive);
    step_to(&g, &r, PHASE_DAY_ANNOUNCE, PHASE_DISCUSS);
    step_to(&g, &r, PHASE_DISCUSS, PHASE_NOMINATE);

    for (int i = 1; i < 5; i++) CHECK(game_nominate(&g, i, 0) == GE_OK);
    CHECK(game_nominate(&g, 0, -1) == GE_OK);
    CHECK(game_phase_done(&g));
    step_to(&g, &r, PHASE_NOMINATE, PHASE_DEFENSE);
    CHECK(r.nominee == 0 && r.votes[0] == -1 && r.ndeaths == 0);
    for (int i = 1; i < 5; i++) CHECK(r.votes[i] == 0);
    step_to(&g, &r, PHASE_DEFENSE, PHASE_FINAL_VOTE);

    for (int i = 1; i < 5; i++) CHECK(game_final(&g, i, FV_HANG) == GE_OK);
    CHECK(game_phase_done(&g));
    step_to(&g, &r, PHASE_FINAL_VOTE, PHASE_ENDED);
    CHECK(r.hang == 4 && r.spare == 0 && r.hanged == 0);
    CHECK(r.votes[0] == FV_NONE && r.votes[4] == FV_HANG);
    check_one_death(&g, &r, 0, DC_HANGED);
    CHECK(r.winner == WIN_VILLAGE);
    check_won(&g, won);
}

static void test_full_game_wolves(void)
{
    static const int won[5] = { 1, 0, 0, 0, 0 };
    Game g;
    GameReport r;
    game_init_fixed(&g, 5, N7, R5);
    step_to(&g, &r, PHASE_ROLE_REVEAL, PHASE_NIGHT);
    CHECK(game_wolf_vote(&g, 0, 3) == GE_OK);       /* dem 1 */
    step_to(&g, &r, PHASE_NIGHT, PHASE_DAY_ANNOUNCE);
    check_one_death(&g, &r, 3, DC_BITTEN);
    step_to(&g, &r, PHASE_DAY_ANNOUNCE, PHASE_DISCUSS);
    step_to(&g, &r, PHASE_DISCUSS, PHASE_NOMINATE);

    CHECK(game_nominate(&g, 0, 4) == GE_OK);
    CHECK(game_nominate(&g, 1, 4) == GE_OK);
    step_to(&g, &r, PHASE_NOMINATE, PHASE_DEFENSE);
    CHECK(r.nominee == 4 && r.votes[0] == 4 && r.votes[3] == -2);
    step_to(&g, &r, PHASE_DEFENSE, PHASE_FINAL_VOTE);
    CHECK(game_final(&g, 0, FV_HANG) == GE_OK);
    CHECK(game_final(&g, 1, FV_HANG) == GE_OK);
    CHECK(game_final(&g, 2, FV_SPARE) == GE_OK);
    step_to(&g, &r, PHASE_FINAL_VOTE, PHASE_NIGHT);
    CHECK(r.hang == 2 && r.spare == 1 && r.hanged == 4 && g.day == 2);
    check_one_death(&g, &r, 4, DC_HANGED);

    CHECK(game_wolf_vote(&g, 0, 2) == GE_OK);       /* dem 2 */
    step_to(&g, &r, PHASE_NIGHT, PHASE_DAY_ANNOUNCE);
    check_one_death(&g, &r, 2, DC_BITTEN);
    CHECK(r.winner == WIN_NONE);
    step_to(&g, &r, PHASE_DAY_ANNOUNCE, PHASE_ENDED);
    CHECK(r.winner == WIN_WOLVES && r.ndeaths == 0);
    check_won(&g, won);
}

/* Kenh Soi khong bao gio tra cho nguoi khong phai Soi; ghi lai pha da qua. */
static void check_no_leak(const Game *g, unsigned *seen)
{
    *seen |= 1u << g->phase;
    for (int i = 0; i < g->n; i++)
        if (!game_is_wolf(g->p[i].role))
            CHECK(game_chat_channel(g, i) != CH_WOLF);
}

static void leak_step(Game *g, unsigned *seen)
{
    GameReport r;
    step(g, &r);
    check_no_leak(g, seen);
}

static void test_secret_api(void)
{
    Game g;
    unsigned seen = 0;
    int x = -1;
    game_init_fixed(&g, 7, N7, R7);
    check_no_leak(&g, &seen);
    leak_step(&g, &seen);                           /* NIGHT */
    CHECK(game_see(&g, CID, DAN, &x) == GE_OK && x == 0);
    CHECK(game_wolfseer(&g, BOB, DAN, &x) == GE_OK && x == 0);
    wolves_bite(&g, DAN);
    leak_step(&g, &seen);                           /* WITCH */
    for (int i = 0; i < 3; i++) leak_step(&g, &seen); /* toi NOMINATE */
    CHECK(g.phase == PHASE_NOMINATE);
    CHECK(game_nominate(&g, ANN, FAY) == GE_OK);
    leak_step(&g, &seen);                           /* DEFENSE */
    leak_step(&g, &seen);                           /* FINAL_VOTE */
    CHECK(game_final(&g, ANN, FV_HANG) == GE_OK);
    leak_step(&g, &seen);                           /* HUNTER */
    CHECK(g.phase == PHASE_HUNTER);
    leak_step(&g, &seen);                           /* NIGHT 2 */
    CHECK(game_see(&g, CID, BOB, &x) == GE_OK && x == 1);
    CHECK(game_wolfseer(&g, BOB, CID, &x) == GE_OK && x == 1);
    GameReport r;
    quit(&g, ANN, &r);
    check_no_leak(&g, &seen);
    quit(&g, BOB, &r);
    check_no_leak(&g, &seen);                       /* ENDED */
    CHECK(g.phase == PHASE_ENDED);
    CHECK(seen == (1u << PHASE__COUNT) - 1);        /* du moi pha */
}

int main(void)
{
    test_deal_table();
    test_deal_examples();
    test_deal_bad_n();
    test_deal_shuffle();
    test_init_find();
    test_wolf_mates();
    test_names();
    test_report_init();
    test_wolf_vote();
    test_wolf_tie();
    test_seer_results();
    test_guard_self();
    test_night_bite_guard();
    test_night_bite();
    test_night_bite_witch_save();
    test_witch_save_guarded();
    test_witch_self_save();
    test_witch_no_bite();
    test_elder();
    test_poison_vs_guard();
    test_both_potions();
    test_bitten_and_poisoned();
    test_witch_rules();
    test_bad_indices();
    test_witch_dead_skip();
    test_night_records();
    test_guard_rules();
    test_witch_save_once();
    test_witch_poison_once();
    test_witch_empty_has_phase();
    test_witch_done_after_action();
    test_elder_twice();
    test_tally_quit();
    test_bite_victim_quit();
    test_phase_sequence();
    test_nominate();
    test_nominate_quit();
    test_final_vote();
    test_idiot_hanged();
    test_idiot_other_death();
    test_hunter_poisoned();
    test_hunter_hanged();
    test_hunter_night_parity();
    test_quit_nominee();
    test_quit_hunter_and_dead();
    test_quit_win();
    test_win_order();
    test_chat_channel();
    test_ended_noop();
    test_hunter_no_target();
    test_score_floor();
    test_player_won();
    test_full_game_village();
    test_full_game_wolves();
    test_secret_api();
    test_accessors();
    printf("test_game: %d/%d %s\n", g_checks - g_fails, g_checks,
           g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
