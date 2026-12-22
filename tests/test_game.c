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
    printf("test_game: %d/%d %s\n", g_checks - g_fails, g_checks,
           g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
