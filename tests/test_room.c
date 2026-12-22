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
#define MAXREC 256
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
    room_init(on_notify, on_log, 60000);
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
    { int none[4]; CHECK(room_list(none, 4) == 0); }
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

static void test_not_in_room_denied(void)
{
    begin();
    CHECK(room_kick("Zed", "x") == RM_NOT_IN_ROOM);
    CHECK(has_log("ACCESS_DENIED KICK"));
    CHECK(room_set_role("Zed", "seer", 0) == RM_NOT_IN_ROOM);
    CHECK(has_log("ACCESS_DENIED ROLESET"));
    CHECK(room_leave("Zed") == RM_NOT_IN_ROOM);
    int n = g_nlg;
    CHECK(room_owner_check("Zed", "INVITE") == RM_NOT_IN_ROOM);
    CHECK(g_nlg == n + 1 && has_log("ACCESS_DENIED KICK"));
    CHECK(strncmp(g_lg[n].text, "ACCESS_DENIED INVITE", 20) == 0);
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


/* ---- Task 2: xin vao, moi, duoi, het han ---- */
static int ev_index(const char *user, const char *line)
{
    for (int i = 0; i < g_nev; i++)
        if (strcmp(g_ev[i].user, user) == 0 && strcmp(g_ev[i].text, line) == 0) return i;
    return -1;
}

/* user xin vao phong id roi chu duyet */
static void join(int id, const char *owner, const char *user)
{
    room_join_req(user, id, 1000);
    room_join_accept(owner, user);
}

/* phong id (chu owner) them thanh vien U<from>..U<to-1> */
static void fill(int id, const char *owner, int from, int to)
{
    char nm[16];
    for (int i = from; i < to; i++) {
        snprintf(nm, sizeof nm, "U%d", i);
        join(id, owner, nm);
    }
}

static void test_join_flow(void)
{
    int id;
    begin();
    room_create("Ann", "Phong 1", &id);
    room_create("Cid", "Phong 2", &id);
    CHECK(room_join_req("Bob", 1, 1000) == RM_OK);
    CHECK(has_ev("Ann", "EVT|JOIN_REQ|Bob"));
    CHECK(room_join_req("Bob", 2, 1000) == RM_REQ_PENDING);
    CHECK(room_join_accept("Ann", "BOB") == RM_OK);
    CHECK(room_of("Bob") == 1);
    const Room *r = room_get(1);
    CHECK(r && r->n == 2 && strcmp(r->members[0], "Ann") == 0 && strcmp(r->members[1], "Bob") == 0);
    CHECK(has_ev("Bob", "EVT|ROOM_INFO|1|Phong 1|Ann|WAITING|2/12|Ann,Bob|"
                        "WOLFSEER,SEER,GUARD,WITCH,HUNTER,ELDER,IDIOT"));
    CHECK(has_ev("Ann", "EVT|ROOM_JOIN|Bob"));
    CHECK(!has_ev("Bob", "EVT|ROOM_JOIN|Bob"));
    CHECK(has_log("JOIN_REQ id=1"));
    CHECK(has_log("JOIN_ACCEPT id=1"));
    CHECK(has_log("ROOM_JOIN id=1"));
    CHECK(room_next_deadline() == -1);
    room_free();
}

static void test_join_errors(void)
{
    int id;
    begin();
    room_create("Ann", "R1", &id);
    join(1, "Ann", "Bob");
    room_create("Pat", "R2", &id);
    room_create("Own", "R3", &id);
    fill(3, "Own", 1, 12);
    CHECK(room_get(3)->n == 12);
    CHECK(room_join_req("Zed", 99, 0) == RM_NO_SUCH_ROOM);
    CHECK(room_join_req("Zed", 0, 0) == RM_NO_SUCH_ROOM);
    CHECK(room_join_req("Bob", 2, 0) == RM_ALREADY_IN_ROOM);
    room_set_state(2, ROOM_PLAYING);
    CHECK(room_join_req("Zed", 2, 0) == RM_PLAYING);
    CHECK(room_join_req("Zed", 3, 0) == RM_FULL);
    CHECK(room_join_accept("Bob", "Cid") == RM_NOT_OWNER);
    CHECK(has_log("ACCESS_DENIED JOIN_ACCEPT"));
    CHECK(room_join_accept("Zed", "Cid") == RM_NOT_IN_ROOM);
    CHECK(room_join_accept("Ann", "Cid") == RM_NO_REQUEST);
    CHECK(room_join_reject("Ann", "Cid") == RM_NO_REQUEST);
    CHECK(room_join_reject("Bob", "Cid") == RM_NOT_OWNER);
    CHECK(room_join_cancel("Zed") == RM_NO_REQUEST);

    CHECK(room_join_req("Zed", 1, 0) == RM_OK);
    CHECK(room_join_reject("Ann", "zed") == RM_OK);
    CHECK(has_ev("Zed", "EVT|JOIN_RESULT|1|REJECTED"));
    CHECK(has_log("JOIN_REJECT id=1"));
    CHECK(room_join_cancel("Zed") == RM_NO_REQUEST);
    CHECK(room_join_req("Zed", 1, 0) == RM_OK);
    CHECK(room_join_cancel("Zed") == RM_OK);
    CHECK(has_ev("Ann", "EVT|JOIN_REQ_END|Zed|CANCELLED"));
    CHECK(has_log("JOIN_CANCEL id=1"));
    CHECK(room_next_deadline() == -1);

    /* NULL khong gay UB */
    CHECK(room_join_req(NULL, 1, 0) != RM_OK);
    CHECK(room_join_accept("Ann", NULL) == RM_BAD_TARGET);
    CHECK(room_join_accept(NULL, "Zed") == RM_NOT_IN_ROOM);
    CHECK(room_invite("Ann", NULL, 0) == RM_BAD_TARGET);
    CHECK(room_kick("Ann", NULL) == RM_BAD_TARGET);
    CHECK(room_owner_check("Ann", "INVITE") == RM_OK);
    CHECK(room_owner_check("zed", "INVITE") == RM_NOT_IN_ROOM);
    CHECK(room_join_cancel(NULL) == RM_NO_REQUEST);
    CHECK(room_invite_accept(NULL, 1) == RM_NO_INVITE);
    room_user_gone(NULL);
    room_resend(NULL);
    CHECK(room_create(NULL, "x", &id) != RM_OK);
    room_free();
}

static void test_accept_full_keeps_request(void)
{
    int id;
    begin();
    room_create("Ann", "R", &id);
    fill(1, "Ann", 1, 10);                       /* 10 nguoi */
    CHECK(room_join_req("X", 1, 0) == RM_OK);
    CHECK(room_join_req("Y", 1, 0) == RM_OK);
    CHECK(room_join_req("Z", 1, 0) == RM_OK);
    CHECK(room_join_accept("Ann", "X") == RM_OK);
    CHECK(room_join_accept("Ann", "Y") == RM_OK);   /* 12 */
    CHECK(room_join_accept("Ann", "Z") == RM_FULL);
    CHECK(room_of("Z") == 0);
    CHECK(room_join_accept("Ann", "Z") == RM_FULL);  /* yeu cau van con */
    room_set_state(1, ROOM_PLAYING);
    CHECK(room_join_accept("Ann", "Z") == RM_PLAYING);
    CHECK(room_join_cancel("Z") == RM_NO_REQUEST);  /* START da huy yeu cau */
    room_free();
}

static void test_invite_full_dropped_log(void)
{
    int id;
    begin();
    room_create("Ann", "R", &id);
    fill(1, "Ann", 1, 10);
    CHECK(room_invite("Ann", "W", 0) == RM_OK);
    CHECK(room_join_req("X", 1, 0) == RM_OK);
    CHECK(room_join_req("Y", 1, 0) == RM_OK);
    CHECK(room_join_accept("Ann", "X") == RM_OK);
    CHECK(room_join_accept("Ann", "Y") == RM_OK);   /* 12 */
    CHECK(room_invite_accept("W", 1) == RM_FULL);
    CHECK(has_log("INVITE_CANCEL id=1 target=W reason=CANCELLED"));
    room_free();
}

static void test_owner_transfer(void)
{
    int id;
    begin();
    room_create("Ann", "R", &id);
    join(1, "Ann", "Bob");
    join(1, "Ann", "Cid");
    CHECK(room_join_req("Dan", 1, 1000) == RM_OK);
    g_nev = 0;
    CHECK(room_leave("Ann") == RM_OK);
    CHECK(strcmp(room_get(1)->members[0], "Bob") == 0);
    CHECK(has_ev("Bob", "EVT|ROOM_LEAVE|Ann|LEFT"));
    CHECK(has_ev("Cid", "EVT|ROOM_LEAVE|Ann|LEFT"));
    CHECK(has_ev("Bob", "EVT|ROOM_OWNER|Bob"));
    CHECK(has_ev("Cid", "EVT|ROOM_OWNER|Bob"));
    CHECK(has_ev("Bob", "EVT|JOIN_REQ|Dan"));
    CHECK(!has_ev("Cid", "EVT|JOIN_REQ|Dan"));
    CHECK(room_join_accept("Ann", "Dan") == RM_NOT_IN_ROOM);
    CHECK(room_join_accept("Bob", "Dan") == RM_OK);
    CHECK(room_of("Dan") == 1);
    room_free();
}

static void test_delete_cascade(void)
{
    int id;
    begin();
    room_create("Ann", "R", &id);
    CHECK(room_join_req("Dan", 1, 1000) == RM_OK);
    CHECK(room_invite("Ann", "Eve", 1000) == RM_OK);
    CHECK(room_next_deadline() == 61000);
    CHECK(room_leave("Ann") == RM_OK);
    CHECK(has_ev("Dan", "EVT|JOIN_RESULT|1|CANCELLED"));
    CHECK(has_ev("Eve", "EVT|INVITE_END|1|CANCELLED"));
    CHECK(room_next_deadline() == -1);
    CHECK(room_join_cancel("Dan") == RM_NO_REQUEST);
    CHECK(room_invite_accept("Eve", 1) == RM_NO_INVITE);
    room_free();
}

static void test_start_cancels(void)
{
    int id, other;
    begin();
    room_create("Ann", "R", &id);
    room_create("Own", "R2", &other);
    CHECK(room_join_req("Dan", id, 1000) == RM_OK);
    CHECK(room_invite("Ann", "Eve", 1000) == RM_OK);
    CHECK(room_join_req("Kim", other, 2000) == RM_OK);
    room_set_state(id, ROOM_WAITING);             /* WAITING khong huy gi */
    CHECK(room_next_deadline() == 61000);
    room_set_state(id, ROOM_PLAYING);
    CHECK(has_ev("Dan", "EVT|JOIN_RESULT|1|CANCELLED"));
    CHECK(has_ev("Eve", "EVT|INVITE_END|1|CANCELLED"));
    CHECK(!has_ev("Kim", "EVT|JOIN_RESULT|2|CANCELLED"));
    CHECK(room_next_deadline() == 62000);         /* phong khac con nguyen */
    CHECK(room_join_cancel("Dan") == RM_NO_REQUEST);
    CHECK(room_invite_accept("Eve", id) == RM_NO_INVITE);
    CHECK(room_join_accept("Ann", "Dan") == RM_PLAYING);
    room_set_state(id, ROOM_WAITING);
    CHECK(room_join_accept("Ann", "Dan") == RM_NO_REQUEST);
    room_free();
}

static void test_invite_flow(void)
{
    int id;
    begin();
    room_create("Ann", "Phong 1", &id);
    room_create("Dan", "Phong 2", &id);
    CHECK(room_invite("Ann", "Bob", 1000) == RM_OK);
    CHECK(has_ev("Bob", "EVT|INVITED|1|Phong 1|Ann"));
    CHECK(has_log("INVITE id=1"));
    CHECK(room_invite("Ann", "BOB", 1000) == RM_ALREADY_INVITED);
    CHECK(room_invite("Ann", "ann", 1000) == RM_BAD_TARGET);
    CHECK(room_invite("Ann", "Dan", 1000) == RM_TARGET_IN_ROOM);
    CHECK(room_invite("Zed", "Eve", 1000) == RM_NOT_IN_ROOM);
    CHECK(room_invite_accept("Bob", 1) == RM_OK);
    CHECK(room_of("Bob") == 1);
    CHECK(has_ev("Ann", "EVT|INVITE_RESULT|Bob|ACCEPTED"));
    CHECK(has_ev("Ann", "EVT|ROOM_JOIN|Bob"));
    CHECK(has_ev("Bob", "EVT|ROOM_INFO|1|Phong 1|Ann|WAITING|2/12|Ann,Bob|"
                        "WOLFSEER,SEER,GUARD,WITCH,HUNTER,ELDER,IDIOT"));
    CHECK(has_log("INVITE_ACCEPT id=1"));
    CHECK(room_invite("Bob", "Cid", 1000) == RM_NOT_OWNER);
    CHECK(has_log("ACCESS_DENIED INVITE"));
    CHECK(room_invite("Ann", "Cid", 1000) == RM_OK);
    CHECK(room_invite_reject("Cid", 1) == RM_OK);
    CHECK(has_ev("Ann", "EVT|INVITE_RESULT|Cid|REJECTED"));
    CHECK(has_log("INVITE_REJECT id=1"));
    CHECK(room_invite_reject("Cid", 1) == RM_NO_INVITE);
    CHECK(room_invite_accept("Zed", 1) == RM_NO_INVITE);
    CHECK(room_invite_accept("Cid", 2) == RM_NO_INVITE);

    /* chap nhan khi phong da day */
    CHECK(room_invite("Ann", "Fay", 1000) == RM_OK);
    fill(1, "Ann", 1, 11);
    CHECK(room_get(1)->n == 12);
    CHECK(room_invite_accept("Fay", 1) == RM_FULL);
    CHECK(room_invite_accept("Fay", 1) == RM_NO_INVITE);
    CHECK(room_of("Fay") == 0);
    CHECK(room_next_deadline() == -1);
    room_set_state(1, ROOM_PLAYING);
    CHECK(room_invite("Ann", "Gus", 1000) == RM_PLAYING);
    room_free();
}

static void test_one_room_paths(void)
{
    int id;
    begin();
    room_create("O1", "R1", &id);
    room_create("O2", "R2", &id);
    room_create("O3", "R3", &id);
    CHECK(room_join_req("A", 1, 1000) == RM_OK);
    CHECK(room_invite("O2", "A", 1000) == RM_OK);
    CHECK(room_invite("O3", "A", 1000) == RM_OK);
    g_nev = 0;
    CHECK(room_invite_accept("A", 2) == RM_OK);
    CHECK(has_ev("O1", "EVT|JOIN_REQ_END|A|CANCELLED"));
    CHECK(has_ev("O3", "EVT|INVITE_RESULT|A|CANCELLED"));
    CHECK(has_ev("A", "EVT|INVITE_END|3|CANCELLED"));
    CHECK(!has_ev("A", "EVT|INVITE_END|2|CANCELLED"));
    CHECK(has_ev("O2", "EVT|INVITE_RESULT|A|ACCEPTED"));
    CHECK(has_log("JOIN_CANCEL id=1 target=A reason=CANCELLED"));
    CHECK(has_log("INVITE_CANCEL id=3 target=A reason=CANCELLED"));
    CHECK(room_join_accept("O1", "A") == RM_NO_REQUEST);
    CHECK(room_invite_accept("A", 3) == RM_NO_INVITE);
    CHECK(room_of("A") == 2);
    CHECK(room_next_deadline() == -1);

    /* nguoi tao phong cung huy yeu cau / loi moi */
    CHECK(room_join_req("B", 1, 1000) == RM_OK);
    CHECK(room_invite("O2", "B", 1000) == RM_OK);
    g_nev = 0;
    CHECK(room_create("B", "RB", &id) == RM_OK);
    CHECK(has_ev("O1", "EVT|JOIN_REQ_END|B|CANCELLED"));
    CHECK(has_ev("O2", "EVT|INVITE_RESULT|B|CANCELLED"));
    CHECK(has_ev("B", "EVT|INVITE_END|2|CANCELLED"));
    CHECK(room_join_accept("O1", "B") == RM_NO_REQUEST);
    CHECK(room_invite_accept("B", 2) == RM_NO_INVITE);
    CHECK(room_of("B") == id);
    CHECK(room_next_deadline() == -1);

    /* da o phong thi khong xin / nhan duoc nua */
    CHECK(room_join_req("B", 1, 1000) == RM_ALREADY_IN_ROOM);
    room_free();
}

static void test_kick(void)
{
    int id;
    begin();
    room_create("Ann", "R", &id);
    join(1, "Ann", "Bob");
    join(1, "Ann", "Cid");
    g_nev = 0;
    CHECK(room_kick("Ann", "BOB") == RM_OK);
    CHECK(room_of("Bob") == 0);
    CHECK(has_ev("Bob", "EVT|KICKED_FROM_ROOM|1"));
    CHECK(!has_ev("Bob", "EVT|ROOM_LEAVE|Bob|KICKED"));
    CHECK(has_ev("Ann", "EVT|ROOM_LEAVE|Bob|KICKED"));
    CHECK(has_ev("Cid", "EVT|ROOM_LEAVE|Bob|KICKED"));
    CHECK(has_log("KICK id=1"));
    CHECK(room_kick("Ann", "ann") == RM_BAD_TARGET);
    CHECK(room_kick("Ann", "Zed") == RM_NOT_MEMBER);
    CHECK(room_kick("Cid", "Ann") == RM_NOT_OWNER);
    CHECK(has_log("ACCESS_DENIED KICK"));
    CHECK(room_kick("Bob", "Cid") == RM_NOT_IN_ROOM);
    room_set_state(1, ROOM_PLAYING);
    CHECK(room_kick("Ann", "Cid") == RM_PLAYING);
    CHECK(room_of("Cid") == 1);
    room_free();
}

static void test_expire(void)
{
    int id;
    begin();
    room_create("Ann", "R", &id);
    CHECK(room_join_req("Bob", 1, 1000) == RM_OK);
    CHECK(room_invite("Ann", "Eve", 2000) == RM_OK);
    CHECK(room_next_deadline() == 61000);
    g_nev = 0;
    room_expire(60999);
    CHECK(g_nev == 0);
    room_expire(61000);
    CHECK(has_ev("Bob", "EVT|JOIN_RESULT|1|EXPIRED"));
    CHECK(has_ev("Ann", "EVT|JOIN_REQ_END|Bob|EXPIRED"));
    CHECK(has_log("JOIN_EXPIRE id=1"));
    CHECK(room_next_deadline() == 62000);
    CHECK(room_join_accept("Ann", "Bob") == RM_NO_REQUEST);
    room_expire(62000);
    CHECK(has_ev("Eve", "EVT|INVITE_END|1|EXPIRED"));
    CHECK(has_ev("Ann", "EVT|INVITE_RESULT|Eve|EXPIRED"));
    CHECK(has_log("INVITE_EXPIRE id=1"));
    CHECK(room_next_deadline() == -1);
    CHECK(room_invite_accept("Eve", 1) == RM_NO_INVITE);

    /* nhieu muc cung han: theo thu tu tao; han som truoc */
    CHECK(room_invite("Ann", "E1", 5000) == RM_OK);
    CHECK(room_join_req("X", 1, 5000) == RM_OK);
    CHECK(room_join_req("W", 1, 4000) == RM_OK);
    g_nev = 0;
    room_expire(100000);
    int w = ev_index("W", "EVT|JOIN_RESULT|1|EXPIRED");
    int e1 = ev_index("E1", "EVT|INVITE_END|1|EXPIRED");
    int x = ev_index("X", "EVT|JOIN_RESULT|1|EXPIRED");
    CHECK(w >= 0 && e1 >= 0 && x >= 0 && w < e1 && e1 < x);
    CHECK(room_next_deadline() == -1);
    room_free();
}

static void test_user_gone(void)
{
    int id;
    begin();
    room_create("Ann", "R", &id);
    join(1, "Ann", "Bob");
    CHECK(room_invite("Ann", "Eve", 1000) == RM_OK);
    CHECK(room_join_req("Gus", 1, 1000) == RM_OK);
    g_nev = 0;
    room_user_gone("Ann");
    CHECK(room_of("Ann") == 0);
    CHECK(strcmp(room_get(1)->members[0], "Bob") == 0);
    CHECK(has_ev("Bob", "EVT|ROOM_LEAVE|Ann|DISCONNECTED"));
    CHECK(has_ev("Bob", "EVT|ROOM_OWNER|Bob"));
    CHECK(has_ev("Bob", "EVT|JOIN_REQ|Gus"));
    CHECK(room_next_deadline() == 61000);          /* loi moi + yeu cau con */
    g_nev = 0;
    room_user_gone("Eve");
    CHECK(has_ev("Bob", "EVT|INVITE_RESULT|Eve|CANCELLED"));
    CHECK(g_nev == 1);
    room_user_gone("Gus");
    CHECK(has_ev("Bob", "EVT|JOIN_REQ_END|Gus|CANCELLED"));
    CHECK(room_next_deadline() == -1);
    room_user_gone("Nobody");
    room_user_gone("Bob");
    CHECK(room_get(1) == NULL);
    room_free();
}

static void test_resend(void)
{
    int id;
    begin();
    room_create("Ann", "R", &id);
    join(1, "Ann", "Bob");
    room_create("Cid", "R2", &id);
    CHECK(room_join_req("X", 1, 1000) == RM_OK);
    CHECK(room_join_req("Y", 1, 1000) == RM_OK);
    CHECK(room_invite("Ann", "Eve", 1000) == RM_OK);
    CHECK(room_invite("Cid", "Eve", 1000) == RM_OK);
    g_nev = 0;
    room_resend("Ann");
    CHECK(g_nev == 3);
    CHECK(strncmp(g_ev[0].text, "EVT|ROOM_INFO|1|R|Ann|", 22) == 0 && strcmp(g_ev[0].user, "Ann") == 0);
    CHECK(g_nev >= 3 && strcmp(g_ev[1].text, "EVT|JOIN_REQ|X") == 0);
    CHECK(g_nev >= 3 && strcmp(g_ev[2].text, "EVT|JOIN_REQ|Y") == 0);
    g_nev = 0;
    room_resend("Bob");
    CHECK(g_nev == 1 && strncmp(g_ev[0].text, "EVT|ROOM_INFO|1|", 16) == 0);
    g_nev = 0;
    room_resend("Eve");
    CHECK(g_nev == 2);
    CHECK(has_ev("Eve", "EVT|INVITED|1|R|Ann"));
    CHECK(has_ev("Eve", "EVT|INVITED|2|R2|Cid"));
    g_nev = 0;
    room_resend("Nobody");
    CHECK(g_nev == 0);
    room_free();
}

static void test_info_line(void)
{
    int id;
    char buf[256], small[16];
    begin();
    room_create("Ann", "Phong 1", &id);
    CHECK(room_info_line(1, "OK", buf, sizeof buf) > 0);
    CHECK(strcmp(buf, "OK|ROOM_INFO|1|Phong 1|Ann|WAITING|1/12|Ann|"
                      "WOLFSEER,SEER,GUARD,WITCH,HUNTER,ELDER,IDIOT") == 0);
    join(1, "Ann", "Bob");
    for (int i = 0; i < ROLE__COUNT; i++) room_set_role("Ann", proto_role_name((SpecialRole)i), 0);
    room_set_state(1, ROOM_PLAYING);
    CHECK(room_info_line(1, "EVT", buf, sizeof buf) > 0);
    CHECK(strcmp(buf, "EVT|ROOM_INFO|1|Phong 1|Ann|PLAYING|2/12|Ann,Bob|-") == 0);
    CHECK(room_info_line(9, "OK", buf, sizeof buf) == -1);
    CHECK(room_info_line(1, "OK", small, sizeof small) == -1);
    room_free();
}


/* ---- chong goi lai: hook goi nguoc room_* ---- */
static const char *g_trig_user, *g_trig_pat;
static int g_trig_done;

static void on_notify_re(const char *user, const char *line)
{
    on_notify(user, line);
    if (!g_trig_done && strcmp(user, g_trig_user) == 0 && strstr(line, g_trig_pat)) {
        g_trig_done = 1;
        int before = g_nev;
        room_user_gone(user);
        CHECK(g_nev == before);      /* khong drain long nhau */
    }
}

static void begin_re(const char *user, const char *pat)
{
    g_nev = g_nlg = 0;
    g_trig_user = user; g_trig_pat = pat; g_trig_done = 0;
    room_init(on_notify_re, on_log, 60000);
}

static int in_any_room(const char *user)
{
    int ids[16], n = room_list(ids, 16);
    for (int i = 0; i < n; i++) {
        const Room *r = room_get(ids[i]);
        for (int k = 0; r && k < r->n; k++)
            if (strcmp(r->members[k], user) == 0) return 1;
    }
    return 0;
}

static void test_reentrant_user_gone(void)
{
    int id;
    /* A co yeu cau + loi moi nhieu phong, nhan loi moi phong 1; nhan INVITE_END -> A mat ket noi */
    begin_re("A", "EVT|INVITE_END|");
    room_create("O1", "R1", &id);
    room_create("O2", "R2", &id);
    room_create("O3", "R3", &id);
    CHECK(room_invite("O1", "A", 1000) == RM_OK);
    CHECK(room_invite("O3", "A", 1000) == RM_OK);
    CHECK(room_invite("O2", "A", 1000) == RM_OK);
    CHECK(room_invite("O2", "B", 1000) == RM_OK);
    CHECK(room_invite_accept("A", 1) == RM_OK);
    CHECK(g_trig_done);
    CHECK(room_of("A") == 0);
    CHECK(!in_any_room("A"));
    CHECK(room_get(1) && room_get(1)->n == 1);
    CHECK(has_ev("O1", "EVT|ROOM_LEAVE|A|DISCONNECTED"));
    CHECK(room_join_accept("O1", "A") == RM_NO_REQUEST);
    CHECK(room_invite_accept("A", 2) == RM_NO_INVITE);
    CHECK(room_invite_accept("A", 3) == RM_NO_INVITE);
    CHECK(room_next_deadline() == 61000);          /* con loi moi cua B */
    room_user_gone("B");
    CHECK(room_next_deadline() == -1);
    room_free();

    /* thanh vien bi bo giua vong thong bao: moi nguoi con lai van nhan du */
    begin_re("Bob", "EVT|ROOM_LEAVE|Ann|LEFT");
    room_create("Ann", "R", &id);
    join(1, "Ann", "Bob");
    join(1, "Ann", "Cid");
    join(1, "Ann", "Dan");
    CHECK(room_leave("Ann") == RM_OK);
    CHECK(g_trig_done);
    const Room *r = room_get(1);
    CHECK(r && r->n == 2 && strcmp(r->members[0], "Cid") == 0 && strcmp(r->members[1], "Dan") == 0);
    CHECK(!in_any_room("Ann") && !in_any_room("Bob"));
    CHECK(has_ev("Cid", "EVT|ROOM_LEAVE|Ann|LEFT"));
    CHECK(has_ev("Dan", "EVT|ROOM_LEAVE|Ann|LEFT"));
    CHECK(has_ev("Cid", "EVT|ROOM_LEAVE|Bob|DISCONNECTED"));
    CHECK(has_ev("Dan", "EVT|ROOM_LEAVE|Bob|DISCONNECTED"));
    CHECK(has_ev("Cid", "EVT|ROOM_OWNER|Cid") && has_ev("Dan", "EVT|ROOM_OWNER|Cid"));
    CHECK(!has_log("ROOM_OWNER id=1 new=\n") && !has_log("ROOM_OWNER id=1 new= "));
    room_free();
}

static void test_reentrant_order(void)
{
    int id;
    begin();
    room_create("Ann", "R", &id);
    join(1, "Ann", "Bob");
    join(1, "Ann", "Cid");
    g_nev = g_nlg = 0;
    CHECK(room_leave("Ann") == RM_OK);
    int l = ev_index("Bob", "EVT|ROOM_LEAVE|Ann|LEFT");
    int o = ev_index("Bob", "EVT|ROOM_OWNER|Bob");
    CHECK(l >= 0 && o >= 0 && l < o);
    CHECK(has_log("ROOM_LEAVE id=1"));
    CHECK(has_log("ROOM_OWNER id=1 new=Bob"));
    room_free();
}

int main(void)
{
    test_create_and_get();
    test_room_name();
    test_last_leave_deletes();
    test_leave_not_in_room();
    test_not_in_room_denied();
    test_roleset();
    test_list_order();
    test_err_codes();
    test_join_flow();
    test_join_errors();
    test_accept_full_keeps_request();
    test_invite_full_dropped_log();
    test_owner_transfer();
    test_delete_cascade();
    test_start_cancels();
    test_invite_flow();
    test_one_room_paths();
    test_kick();
    test_expire();
    test_user_gone();
    test_resend();
    test_info_line();
    test_reentrant_user_gone();
    test_reentrant_order();
    printf("test_room: %d/%d %s\n", g_checks - g_fails, g_checks,
           g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
