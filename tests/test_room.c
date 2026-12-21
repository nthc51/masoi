/* Unit test cho server/room.c (khong can mang). */
#include <stdio.h>
#include <string.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../server/room.h"

static int g_checks, g_fails;

#define CHECK(cond) do { \
        g_checks++; \
        if (!(cond)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

/* ---- hook ghi lai ---- */
#define MAXREC 64
static struct { char user[32]; char text[160]; } g_ev[MAXREC], g_lg[MAXREC];
static int g_nev, g_nlg;

static void on_notify(const char *user, const char *line)
{
    if (g_nev < MAXREC) {
        snprintf(g_ev[g_nev].user, sizeof g_ev[0].user, "%s", user);
        snprintf(g_ev[g_nev].text, sizeof g_ev[0].text, "%s", line);
        g_nev++;
    }
}

static void on_log(const char *user, const char *action, const char *detail)
{
    if (g_nlg < MAXREC) {
        snprintf(g_lg[g_nlg].user, sizeof g_lg[0].user, "%s", user ? user : "-");
        snprintf(g_lg[g_nlg].text, sizeof g_lg[0].text, "%s %s", action, detail ? detail : "");
        g_nlg++;
    }
}

static void begin(void)
{
    g_nev = g_nlg = 0;
    room_init(on_notify, on_log, 1000);
}

static int has_ev(const char *user, const char *line)
{
    for (int i = 0; i < g_nev; i++)
        if (strcmp(g_ev[i].user, user) == 0 && strcmp(g_ev[i].text, line) == 0) return 1;
    return 0;
}

static int has_log(const char *prefix)
{
    for (int i = 0; i < g_nlg; i++)
        if (strncmp(g_lg[i].text, prefix, strlen(prefix)) == 0) return 1;
    return 0;
}

static void test_create_and_get(void)
{
    int id = 0;
    begin();
    CHECK(room_create("Ann", "Phong 1", &id) == RM_OK);
    CHECK(id == 1);
    const Room *r = room_get(1);
    CHECK(r != NULL);
    if (r) {
        CHECK(r->n == 1);
        CHECK(strcmp(r->members[0], "Ann") == 0);
        CHECK(r->state == ROOM_WAITING);
        int all = 1;
        for (int i = 0; i < ROLE__COUNT; i++) if (!r->roles[i]) all = 0;
        CHECK(all);
        CHECK(strcmp(r->name, "Phong 1") == 0);
    }
    CHECK(room_of("ann") == 1);
    CHECK(room_of("Bob") == 0);
    CHECK(room_create("ANN", "Phong 2", &id) == RM_ALREADY_IN_ROOM);
    CHECK(room_get(2) == NULL);
    CHECK(has_log("ROOM_CREATE id=1"));
    room_free();
}

static void test_room_name(void)
{
    int id = 0;
    char big[40];
    begin();
    CHECK(room_create("Ann", "  Ph\xc3\xb2ng c\xe1\xbb\xa7""a \xc3\x82n  ", &id) == RM_OK);
    const Room *r = room_get(id);
    CHECK(r && strcmp(r->name, "Ph\xc3\xb2ng c\xe1\xbb\xa7""a \xc3\x82n") == 0);
    room_free();

    begin();
    static const char *const bad[] = { "", "   ", "a|b", "a\tb", "a\x01", "a\x7f" };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++)
        CHECK(room_create("Ann", bad[i], &id) == RM_BAD_NAME);
    memset(big, 'x', 33); big[33] = '\0';
    CHECK(room_create("Ann", big, &id) == RM_BAD_NAME);
    CHECK(room_list(NULL, 0) == 0);
    CHECK(room_of("Ann") == 0);
    memset(big, 'x', 32); big[32] = '\0';
    CHECK(room_create("Ann", big, &id) == RM_OK);
    room_free();
}

static void test_last_leave_deletes(void)
{
    int id = 0, ids[8];
    begin();
    CHECK(room_create("Ann", "R", &id) == RM_OK);
    CHECK(room_leave("Ann") == RM_OK);
    CHECK(room_get(id) == NULL);
    CHECK(room_list(ids, 8) == 0);
    CHECK(room_of("Ann") == 0);
    CHECK(has_log("ROOM_DELETE id=1"));
    CHECK(has_log("ROOM_LEAVE id=1"));
    CHECK(room_create("Ann", "R2", &id) == RM_OK);
    CHECK(id == 2);
    room_free();
}

static void test_leave_not_in_room(void)
{
    begin();
    CHECK(room_leave("Zed") == RM_NOT_IN_ROOM);
    room_free();
}

static void test_roleset(void)
{
    int id = 0;
    begin();
    room_create("Ann", "R", &id);
    CHECK(room_set_role("Ann", "witch", 0) == RM_OK);
    CHECK(room_get(id)->roles[ROLE_WITCH] == 0);
    CHECK(has_ev("Ann", "EVT|ROLESET|WITCH|OFF"));
    CHECK(has_log("ROLESET id=1 WITCH=OFF"));
    int before = g_nev;
    CHECK(room_set_role("Ann", "WITCH", 0) == RM_OK);
    CHECK(g_nev == before);
    CHECK(room_set_role("Ann", "wolf", 1) == RM_BAD_ROLE);
    CHECK(room_set_role("Zed", "witch", 1) == RM_NOT_IN_ROOM);
    CHECK(room_set_role("Ann", "witch", 1) == RM_OK);
    CHECK(has_ev("Ann", "EVT|ROLESET|WITCH|ON"));
    room_set_state(id, ROOM_PLAYING);
    CHECK(room_set_role("Ann", "seer", 0) == RM_PLAYING);
    room_free();
}

static void test_list_order(void)
{
    int id, ids[8];
    begin();
    room_create("Ann", "A", &id);
    room_create("Bob", "B", &id);
    room_create("Cid", "C", &id);
    CHECK(room_list(ids, 8) == 3);
    CHECK(ids[0] == 1 && ids[1] == 2 && ids[2] == 3);
    CHECK(room_list(ids, 2) == 2);
    room_free();
}

static void test_err_codes(void)
{
    CHECK(strcmp(room_err_code(RM_NOT_OWNER), "NOT_OWNER") == 0);
    CHECK(strcmp(room_err_code(RM_BAD_NAME), "BAD_ROOM_NAME") == 0);
    CHECK(strcmp(room_err_code(RM_INTERNAL), "INTERNAL") == 0);
    CHECK(strcmp(room_err_code(RM_NOT_MEMBER), "NOT_IN_THIS_ROOM") == 0);
    CHECK(strcmp(room_err_code(RM_FULL), "ROOM_FULL") == 0);
    CHECK(strcmp(room_err_code(RM_BAD_TARGET), "BAD_TARGET") == 0);
}

int main(void)
{
    test_create_and_get();
    test_room_name();
    test_last_leave_deletes();
    test_leave_not_in_room();
    test_roleset();
    test_list_order();
    test_err_codes();
    printf("test_room: %d/%d %s\n", g_checks - g_fails, g_checks,
           g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
