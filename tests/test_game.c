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

int main(void)
{
    test_deal_table();
    test_deal_examples();
    test_deal_bad_n();
    test_deal_shuffle();
    test_init_find();
    test_wolf_mates();
    test_names();
    printf("test_game: %d/%d %s\n", g_checks - g_fails, g_checks,
           g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
