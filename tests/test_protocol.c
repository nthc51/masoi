/* Unit test cho common/protocol.c (khong can mang). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../client/commands.h"
#include "../client/game_view.h"
#include "../client/history.h"
#include "../client/online.h"
#include "../client/ui.h"
#include "../common/util.h"

static int g_checks, g_fails;

#define CHECK(cond) do { \
        g_checks++; \
        if (!(cond)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

/* ---- bo ghi cac dong ma LineBuf tra ra ---- */
#define MAX_GOT 64
typedef struct {
    char *lines[MAX_GOT];
    int   n;
    const char *stop_at;   /* callback tra 1 khi gap dong nay */
} Got;

static int collect(void *ctx, char *line, int too_long)
{
    Got *g = ctx;
    const char *s = too_long ? "<TOO_LONG>" : line;
    if (g->n < MAX_GOT) {
        size_t len = strlen(s);
        g->lines[g->n] = malloc(len + 1);
        memcpy(g->lines[g->n], s, len + 1);
        g->n++;
    }
    return (g->stop_at && !too_long && strcmp(line, g->stop_at) == 0) ? 1 : 0;
}

static void got_free(Got *g)
{
    for (int i = 0; i < g->n; i++) free(g->lines[i]);
    g->n = 0;
}

static size_t feed_str(LineBuf *lb, const char *s, Got *g)
{
    return lb_feed(lb, s, strlen(s), collect, g);
}

static char *repeat_char(char c, size_t n)
{
    char *s = malloc(n + 1);
    memset(s, c, n);
    s[n] = '\0';
    return s;
}

/* ---- LineBuf ---- */
static void test_lb_two_in_one(void)
{
    LineBuf lb; Got g = {0};
    lb_init(&lb);
    feed_str(&lb, "PING\nPING\n", &g);
    CHECK(g.n == 2 && strcmp(g.lines[0], "PING") == 0 && strcmp(g.lines[1], "PING") == 0);
    got_free(&g);
}

static void test_lb_split_three(void)
{
    LineBuf lb; Got g = {0};
    lb_init(&lb);
    feed_str(&lb, "PI", &g);
    feed_str(&lb, "N", &g);
    CHECK(g.n == 0);
    feed_str(&lb, "G\n", &g);
    CHECK(g.n == 1 && strcmp(g.lines[0], "PING") == 0);
    got_free(&g);
}

static void test_lb_crlf(void)
{
    LineBuf lb; Got g = {0};
    lb_init(&lb);
    feed_str(&lb, "PING\r\n", &g);
    CHECK(g.n == 1 && strcmp(g.lines[0], "PING") == 0);
    got_free(&g);
}

static void test_lb_empty_lines(void)
{
    LineBuf lb; Got g = {0};
    lb_init(&lb);
    feed_str(&lb, "\n\r\n\nPING\n", &g);
    CHECK(g.n == 1 && strcmp(g.lines[0], "PING") == 0);
    got_free(&g);
}

static void test_lb_exact_max(void)
{
    LineBuf lb; Got g = {0};
    char *s = repeat_char('a', MAX_LINE);
    lb_init(&lb);
    feed_str(&lb, s, &g);
    feed_str(&lb, "\n", &g);
    CHECK(g.n == 1 && strlen(g.lines[0]) == MAX_LINE);
    got_free(&g);
    free(s);
}

static void test_lb_too_long(void)
{
    LineBuf lb; Got g = {0};
    char *s = repeat_char('a', MAX_LINE + 1);
    lb_init(&lb);
    feed_str(&lb, s, &g);
    feed_str(&lb, "\nPING\n", &g);
    CHECK(g.n == 2 && strcmp(g.lines[0], "<TOO_LONG>") == 0 && strcmp(g.lines[1], "PING") == 0);
    got_free(&g);
    free(s);
}

static void test_lb_too_long_split(void)
{
    LineBuf lb; Got g = {0};
    char *s = repeat_char('a', 1000);
    lb_init(&lb);
    for (int i = 0; i < 5; i++) feed_str(&lb, s, &g);
    feed_str(&lb, "\nPING\n", &g);
    CHECK(g.n == 2 && strcmp(g.lines[0], "<TOO_LONG>") == 0 && strcmp(g.lines[1], "PING") == 0);
    got_free(&g);
    free(s);
}

static void test_lb_partial_kept(void)
{
    LineBuf lb; Got g = {0};
    lb_init(&lb);
    feed_str(&lb, "PING\nPIN", &g);
    CHECK(g.n == 1 && strcmp(g.lines[0], "PING") == 0);
    feed_str(&lb, "G\n", &g);
    CHECK(g.n == 2 && strcmp(g.lines[1], "PING") == 0);
    got_free(&g);
}

static void test_lb_stop(void)
{
    LineBuf lb; Got g = {0};
    g.stop_at = "B";
    lb_init(&lb);
    size_t used = feed_str(&lb, "A\nB\nC\n", &g);
    CHECK(g.n == 2 && strcmp(g.lines[0], "A") == 0 && strcmp(g.lines[1], "B") == 0);
    CHECK(used == 4);
    got_free(&g);
}

/* '\r' tinh vao MAX_LINE: 2047+"\r\n" nhan, 2048+"\r\n" qua dai */
static void test_lb_crlf_boundary(void)
{
    LineBuf lb; Got g = {0};
    char *s = repeat_char('a', MAX_LINE - 1);
    lb_init(&lb);
    feed_str(&lb, s, &g);
    feed_str(&lb, "\r\n", &g);
    CHECK(g.n == 1 && strlen(g.lines[0]) == MAX_LINE - 1);
    got_free(&g);
    free(s);

    s = repeat_char('a', MAX_LINE);
    lb_init(&lb);
    feed_str(&lb, s, &g);
    feed_str(&lb, "\r\nPING\n", &g);
    CHECK(g.n == 2 && strcmp(g.lines[0], "<TOO_LONG>") == 0 && strcmp(g.lines[1], "PING") == 0);
    got_free(&g);
    free(s);
}

static int stop_on_too_long(void *ctx, char *line, int too_long)
{
    collect(ctx, line, too_long);
    return too_long;
}

/* dung ngay o nhanh too_long; lan feed sau van bo phan con lai cua dong */
static void test_lb_stop_too_long(void)
{
    LineBuf lb; Got g = {0};
    char *s = repeat_char('a', MAX_LINE + 10);
    lb_init(&lb);
    size_t used = lb_feed(&lb, s, MAX_LINE + 10, stop_on_too_long, &g);
    CHECK(used == MAX_LINE + 1);
    CHECK(g.n == 1 && strcmp(g.lines[0], "<TOO_LONG>") == 0);
    feed_str(&lb, s + used, &g);
    feed_str(&lb, "\nPING\n", &g);
    CHECK(g.n == 2 && strcmp(g.lines[1], "PING") == 0);
    got_free(&g);
    free(s);
}

/* ---- proto_split + bang lenh ---- */
static void test_split_basic(void)
{
    char line[] = "LOGIN|bob|secret"; char *f[PROTO_MAX_FIELDS];
    CHECK(proto_split(line, f, PROTO_MAX_FIELDS) == 3);
    CHECK(strcmp(f[0], "LOGIN") == 0 && strcmp(f[1], "bob") == 0 && strcmp(f[2], "secret") == 0);
}

static void test_split_rest(void)
{
    char line[] = "CHAT|a|b|c"; char *f[2];
    CHECK(proto_split(line, f, 2) == 2);
    CHECK(strcmp(f[0], "CHAT") == 0 && strcmp(f[1], "a|b|c") == 0);
}

static void test_split_empty_fields(void)
{
    char line[] = "PING||"; char *f[PROTO_MAX_FIELDS];
    CHECK(proto_split(line, f, PROTO_MAX_FIELDS) == 3);
    CHECK(strcmp(f[0], "PING") == 0 && f[1][0] == '\0' && f[2][0] == '\0');
}

static void test_split_no_sep(void)
{
    char line[] = "PING"; char *f[PROTO_MAX_FIELDS];
    CHECK(proto_split(line, f, PROTO_MAX_FIELDS) == 1);
    CHECK(strcmp(f[0], "PING") == 0);
}

static void test_split_edge(void)
{
    char line[] = "A|B"; char *f[2];
    char empty[] = "";
    CHECK(proto_split(NULL, f, 2) == 0);
    CHECK(proto_split(line, f, 0) == 0);
    CHECK(proto_split(empty, f, 2) == 1 && f[0][0] == '\0');
    CHECK(proto_split(line, f, 1) == 1 && strcmp(f[0], "A|B") == 0);
}

static void test_find_cmd(void)
{
    CHECK(proto_find_cmd("PING") == CMD_PING);
    CHECK(proto_find_cmd("ping") == -1);
    CHECK(proto_find_cmd("") == -1);
    CHECK(proto_find_cmd(NULL) == -1);
    CHECK(proto_cmd_info(CMD_PING)->max_args == 0);
    CHECK(proto_cmd_info(CMD_PING)->min_args == 0);
    CHECK(strcmp(proto_cmd_info(CMD_PING)->name, "PING") == 0);
    CHECK(proto_cmd_info((CmdId)CMD__COUNT) == NULL);
    CHECK(proto_cmd_info(CMD_PING)->auth == 0);
    CHECK(proto_cmd_info(CMD_REGISTER)->auth == 0);
    CHECK(proto_cmd_info(CMD_LOGOUT)->auth == 1);
    CHECK(proto_find_cmd("LOGIN") == CMD_LOGIN);
}

/* ---- client/commands.c ---- */
static void test_cmd_translate(void)
{
    char out[MAX_LINE + 1];
    CHECK(cmd_translate("/ping", "", out, sizeof out) == CL_SEND && strcmp(out, "PING") == 0);
    CHECK(cmd_translate("/exit", "", out, sizeof out) == CL_QUIT);
    CHECK(cmd_translate("/raw X|Y", "", out, sizeof out) == CL_SEND && strcmp(out, "X|Y") == 0);
    CHECK(cmd_translate("/help", "", out, sizeof out) == CL_NONE);
    CHECK(cmd_translate("/abc", "", out, sizeof out) == CL_LOCAL_ERR);
    CHECK(cmd_translate("xin chao", "", out, sizeof out) == CL_SEND
          && strcmp(out, "CHAT|xin chao") == 0);
    CHECK(cmd_translate("", "", out, sizeof out) == CL_NONE);
    /* bien: /raw rong, ten lenh co tien to giong, out qua nho */
    CHECK(cmd_translate("/raw", "", out, sizeof out) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/raw ", "", out, sizeof out) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/pingx", "", out, sizeof out) == CL_LOCAL_ERR);
    char small[4];
    CHECK(cmd_translate("xin chao", "", small, sizeof small) == CL_LOCAL_ERR);
}

static int tr(const char *in, char *out, size_t sz, const char *want)
{
    return cmd_translate(in, "", out, sz) == CL_SEND && strcmp(out, want) == 0;
}

static void test_cmd_translate_account(void)
{
    char out[MAX_LINE + 1];
    size_t n = sizeof out;
    CHECK(tr("/register bob secret1", out, n, "REGISTER|bob|secret1"));
    CHECK(tr("/login bob secret1", out, n, "LOGIN|bob|secret1"));
    CHECK(tr("/logout", out, n, "LOGOUT"));
    CHECK(tr("/chpass old1234 new1234", out, n, "CHPASS|old1234|new1234"));
    CHECK(tr("/profile", out, n, "PROFILE"));
    CHECK(tr("/profile bob", out, n, "PROFILE|bob"));
    CHECK(tr("/top", out, n, "LEADERBOARD"));
    CHECK(tr("/online", out, n, "ONLINE"));
    CHECK(tr("/history", out, n, "HISTORY"));
    CHECK(cmd_translate("/history x", "", out, n) == CL_LOCAL_ERR);
    CHECK(tr("/login   bob    secret1  ", out, n, "LOGIN|bob|secret1"));
    CHECK(cmd_translate("/login bob", "", out, n) == CL_LOCAL_ERR
          && strncmp(out, "Dung: /login", 12) == 0);
    CHECK(cmd_translate("/login bob a b", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/login bo|b secret1", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/register bob", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/chpass a", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/profile a b", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/profile a|b", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/top x", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/logout x", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/online x", "", out, n) == CL_LOCAL_ERR);
}

static void test_cmd_translate_room(void)
{
    char out[MAX_LINE + 1];
    size_t n = sizeof out;
    CHECK(tr("/rooms", out, n, "ROOM_LIST"));
    CHECK(tr("/create Phong thu", out, n, "ROOM_CREATE|Phong thu"));
    CHECK(tr("/create   Phong  hai", out, n, "ROOM_CREATE|Phong  hai"));
    CHECK(tr("/info", out, n, "ROOM_INFO"));
    CHECK(tr("/roles", out, n, "ROOM_INFO"));
    CHECK(tr("/leave", out, n, "ROOM_LEAVE"));
    CHECK(tr("/join 3", out, n, "JOIN_REQ|3"));
    CHECK(tr("/cancel", out, n, "JOIN_CANCEL"));
    CHECK(tr("/accept bob", out, n, "JOIN_ACCEPT|bob"));
    CHECK(tr("/reject bob", out, n, "JOIN_REJECT|bob"));
    CHECK(tr("/invite bob", out, n, "INVITE|bob"));
    CHECK(tr("/agree 2", out, n, "INVITE_ACCEPT|2"));
    CHECK(tr("/decline 2", out, n, "INVITE_REJECT|2"));
    CHECK(tr("/kick bob", out, n, "KICK|bob"));
    CHECK(tr("/role witch off", out, n, "ROLESET|witch|off"));
    CHECK(cmd_translate("/create", "", out, n) == CL_LOCAL_ERR
          && strncmp(out, "Dung: /create", 13) == 0);
    CHECK(cmd_translate("/create   ", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/create a|b", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/join", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/join 1 2", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/role witch", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/role witch on x", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/rooms x", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/kick", "", out, n) == CL_LOCAL_ERR);
}

/* Ten lenh client gui phai khop protocol.h (loi bai dau gia: lech ten/so truong). */
static void test_client_matches_protocol(void)
{
    static const char *const slash[] = { "ping", "register", "login", "logout",
        "chpass", "profile", "top", "online", "history", "rooms", "create", "info", "roles",
        "leave", "join", "cancel", "accept", "reject", "invite", "agree",
        "decline", "kick", "role", "start", "bite", "wsee", "see", "guard",
        "save", "poison", "pass", "nominate", "noone", "hang", "spare", "shoot", "quit" };
    int seen[CMD__COUNT] = { 0 };
    char in[128], out[MAX_LINE + 1];
    for (size_t s = 0; s < sizeof slash / sizeof slash[0]; s++) {
        for (int na = 0; na <= 3; na++) {
            size_t len = (size_t)snprintf(in, sizeof in, "/%s", slash[s]);
            for (int k = 0; k < na; k++)
                len += (size_t)snprintf(in + len, sizeof in - len, " a%d", k);
            if (cmd_translate(in, "", out, sizeof out) != CL_SEND) continue;
            char *f[PROTO_MAX_FIELDS];
            int nf = proto_split(out, f, PROTO_MAX_FIELDS);
            int id = proto_find_cmd(f[0]);
            CHECK(id >= 0);
            if (id < 0) continue;
            const CmdInfo *ci = proto_cmd_info((CmdId)id);
            CHECK(nf - 1 >= ci->min_args && nf - 1 <= ci->max_args);
            seen[id] = 1;
        }
    }
    CHECK(cmd_translate("xin chao", "", out, sizeof out) == CL_SEND);
    if (proto_find_cmd("CHAT") >= 0) seen[proto_find_cmd("CHAT")] = 1;
    for (int i = 0; i < CMD__COUNT; i++) CHECK(seen[i]);

    /* tien to ONLINE cua online.c phai la "OK|<ten ONLINE>|" */
    OnlineAcc a;
    int done = 0;
    char line[64];
    snprintf(line, sizeof line, "OK|%s|1/1|ann", proto_cmd_info(CMD_ONLINE)->name);
    online_init(&a);
    CHECK(online_feed(&a, line, out, sizeof out, &done) == 1 && done);
}

static void test_online_acc(void)
{
    OnlineAcc a;
    char out[512];
    int done;
    online_init(&a);
    CHECK(online_feed(&a, "OK|PING|PONG", out, sizeof out, &done) == 0);
    CHECK(online_feed(&a, "OK|ONLINE|1/2|ann,bob", out, sizeof out, &done) == 1 && !done);
    CHECK(online_feed(&a, "OK|ONLINE|2/2|cat", out, sizeof out, &done) == 1 && done);
    CHECK(strcmp(out, "Online (3): ann, bob, cat") == 0);
    /* i quay lai 1 giua chung -> bat dau lai */
    online_feed(&a, "OK|ONLINE|1/2|x", out, sizeof out, &done);
    online_feed(&a, "OK|ONLINE|1/1|ann", out, sizeof out, &done);
    CHECK(done && strcmp(out, "Online (1): ann") == 0);
    /* dong hong -> reset, khong in */
    online_feed(&a, "OK|ONLINE|1/2|x", out, sizeof out, &done);
    CHECK(online_feed(&a, "OK|ONLINE|zz|y", out, sizeof out, &done) == 1 && !done);
    CHECK(online_feed(&a, "OK|ONLINE|2/2|y", out, sizeof out, &done) == 1 && !done);
    /* qua 200 ten: bo phan thua */
    char row[1500];
    size_t len = 0;
    for (int i = 0; i < 210; i++)
        len += (size_t)snprintf(row + len, sizeof row - len, "%su%d", i ? "," : "", i);
    char line[1700];
    snprintf(line, sizeof line, "OK|ONLINE|1/1|%s", row);
    static char big[8192];
    online_feed(&a, line, big, sizeof big, &done);
    CHECK(done && strncmp(big, "Online (200): ", 14) == 0);
}

static void test_cmd_translate_game(void)
{
    char out[MAX_LINE + 1];
    size_t n = sizeof out;
    CHECK(tr("/start", out, n, "START"));
    CHECK(tr("/bite bob", out, n, "WOLF_VOTE|bob"));
    CHECK(tr("/wsee bob", out, n, "WOLFSEER|bob"));
    CHECK(tr("/see bob", out, n, "SEE|bob"));
    CHECK(tr("/guard bob", out, n, "GUARD|bob"));
    CHECK(tr("/save", out, n, "WITCH_SAVE"));
    CHECK(tr("/poison bob", out, n, "WITCH_POISON|bob"));
    CHECK(tr("/pass", out, n, "WITCH_SKIP"));
    CHECK(tr("/nominate bob", out, n, "NOMINATE|bob"));
    CHECK(tr("/noone", out, n, "NOMINATE_SKIP"));
    CHECK(tr("/hang", out, n, "FINAL|HANG"));
    CHECK(tr("/spare", out, n, "FINAL|SPARE"));
    CHECK(tr("/shoot bob", out, n, "SHOOT|bob"));
    CHECK(tr("/quit", out, n, "QUIT_GAME"));
    CHECK(cmd_translate("/exit", "", out, n) == CL_QUIT);
    CHECK(cmd_translate("/start x", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/hang x", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/bite", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/shoot a b", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/see a|b", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/help", "", out, n) == CL_NONE && strstr(out, "Trong van") != NULL
          && strstr(out, "/exit") != NULL);
}

static void test_game_cmd_table(void)
{
    static const struct { const char *n; int min, max, tail; } rc[] = {
        {"START",0,0,0},{"CHAT",1,1,1},{"WOLF_VOTE",1,1,0},{"WOLFSEER",1,1,0},{"SEE",1,1,0},
        {"GUARD",1,1,0},{"WITCH_SAVE",0,0,0},{"WITCH_POISON",1,1,0},{"WITCH_SKIP",0,0,0},
        {"NOMINATE",1,1,0},{"NOMINATE_SKIP",0,0,0},{"FINAL",1,1,0},{"SHOOT",1,1,0},
        {"QUIT_GAME",0,0,0} };
    for (size_t i = 0; i < sizeof rc / sizeof rc[0]; i++) {
        int id = proto_find_cmd(rc[i].n);
        CHECK(id >= 0);
        if (id < 0) continue;
        const CmdInfo *ci = proto_cmd_info((CmdId)id);
        CHECK(ci->min_args == rc[i].min && ci->max_args == rc[i].max);
        CHECK(ci->auth == 1 && ci->tail == rc[i].tail);
    }
}

/* Ket qua dai dung MAX_LINE thi gui; vuot MAX_LINE thi CL_LOCAL_ERR, khong cat cut,
 * ke ca khi bo dem out du lon. */
static void test_cmd_translate_max_line(void)
{
    static char big[2 * MAX_LINE + 16];
    char in[MAX_LINE + 16];
    char *a;

    /* /raw <MAX_LINE byte> -> dung MAX_LINE */
    a = repeat_char('A', MAX_LINE);
    snprintf(in, sizeof in, "/raw %s", a);
    CHECK(cmd_translate(in, "", big, sizeof big) == CL_SEND && strlen(big) == MAX_LINE);
    free(a);

    /* /raw <MAX_LINE+1 byte> -> loi, out khong chua dong bi cat */
    a = repeat_char('A', MAX_LINE + 1);
    snprintf(in, sizeof in, "/raw %s", a);
    CHECK(cmd_translate(in, "", big, sizeof big) == CL_LOCAL_ERR && big[0] != 'A');
    free(a);

    /* CHAT|<MAX_LINE-5> = MAX_LINE -> gui; them 1 byte -> loi */
    a = repeat_char('b', MAX_LINE - 5);
    CHECK(cmd_translate(a, "", big, sizeof big) == CL_SEND && strlen(big) == MAX_LINE);
    free(a);
    a = repeat_char('b', MAX_LINE - 4);
    CHECK(cmd_translate(a, "", big, sizeof big) == CL_LOCAL_ERR
          && strncmp(big, "CHAT|", 5) != 0);
    free(a);
}

static void test_time_scale(void)
{
    /* gia tri env chi doc 1 lan (cache) nen test chi dat 1 gia tri */
    setenv("WW_TIME_SCALE", "0.2", 1);
    CHECK(util_scaled_ms(60) == 12000);
    CHECK(util_scaled_ms(0) == 1);
    long long a = util_now_ms();
    long long b = util_now_ms();
    CHECK(b >= a);
}

static void test_roles(void)
{
    CHECK(proto_find_role("witch") == ROLE_WITCH);
    CHECK(proto_find_role("WolfSeer") == ROLE_WOLFSEER);
    CHECK(proto_find_role("wolf") == -1);
    CHECK(proto_find_role(NULL) == -1);
    CHECK(strcmp(proto_role_name(ROLE_IDIOT), "IDIOT") == 0);
    CHECK(proto_role_name((SpecialRole)ROLE__COUNT) == NULL);
    CHECK(ROLE__COUNT == 7);

    static const struct { const char *n; int min, max; } rc[] = {
        {"ROOM_CREATE",1,1},{"ROOM_LIST",0,0},{"ROOM_INFO",0,0},{"ROOM_LEAVE",0,0},
        {"JOIN_REQ",1,1},{"JOIN_CANCEL",0,0},{"JOIN_ACCEPT",1,1},{"JOIN_REJECT",1,1},
        {"INVITE",1,1},{"INVITE_ACCEPT",1,1},{"INVITE_REJECT",1,1},{"KICK",1,1},
        {"ROLESET",2,2} };
    for (size_t i = 0; i < sizeof rc / sizeof rc[0]; i++) {
        int id = proto_find_cmd(rc[i].n);
        CHECK(id >= 0);
        if (id < 0) continue;
        const CmdInfo *ci = proto_cmd_info((CmdId)id);
        CHECK(ci->min_args == rc[i].min && ci->max_args == rc[i].max && ci->auth == 1);
        CHECK(ci->tail == (strcmp(rc[i].n, "ROOM_CREATE") == 0));
    }
}

/* ---- client/game_view.c ---- */
static void test_gv_feed(void)
{
    GameView v;
    char out[1024];
    gv_init(&v);
    CHECK(strcmp(gv_phase(&v), "") == 0);
    gv_feed(&v, "EVT|GAME_START|7|5|ann,bob,cid,dan,eve", 1000);
    gv_feed(&v, "EVT|ROLE|SEER|-", 1000);
    gv_feed(&v, "EVT|PHASE|NIGHT|1|30", 1000);
    CHECK(strcmp(gv_phase(&v), "NIGHT") == 0);
    CHECK(gv_status(&v, 11000, out, sizeof out) == 1);
    CHECK(strstr(out, "NIGHT") && strstr(out, "20") && strstr(out, "SEER"));
    CHECK(strstr(out, "Song: ann, bob, cid, dan, eve") != NULL);
    CHECK(strstr(out, "Chet: -") != NULL);
    /* chat gia dang su kien khong doi trang thai */
    gv_feed(&v, "EVT|CHAT|PUBLIC|bob|EVT|PHASE|WITCH|1|30", 2000);
    CHECK(strcmp(gv_phase(&v), "NIGHT") == 0);
    gv_feed(&v, "EVT|DEATH|bob|WOLF|NIGHT", 12000);
    gv_status(&v, 12000, out, sizeof out);
    CHECK(strstr(out, "Song: ann, cid, dan, eve") && strstr(out, "Chet: bob"));
    gv_feed(&v, "EVT|GAME_END|VILLAGE", 13000);
    CHECK(strcmp(gv_phase(&v), "") == 0);
    CHECK(gv_status(&v, 13000, out, sizeof out) == 0 && out[0] != '\0');
    CHECK(gv_poll_timeout(&v, 13000) == -1);

    /* dong doi Soi; qua han thi con 0 s; pha ENDED = khong con pha */
    gv_feed(&v, "EVT|GAME_START|8|5|ann,bob,cid,dan,eve", 0);
    gv_feed(&v, "EVT|ROLE|WOLF|ann,bob", 0);
    gv_feed(&v, "EVT|PHASE|DISCUSS|2|30", 0);
    gv_status(&v, 99000, out, sizeof out);
    CHECK(strstr(out, "con 0 s") && strstr(out, "ann,bob") && strstr(out, "Chet: -"));
    gv_feed(&v, "EVT|PHASE|ENDED|2|0", 0);
    CHECK(strcmp(gv_phase(&v), "") == 0);

    /* roi van / roi phong / dang xuat -> quen van */
    static const char *const bye[] = { "OK|QUIT_GAME", "OK|ROOM_LEAVE", "OK|LOGOUT" };
    for (int i = 0; i < 3; i++) {
        gv_feed(&v, "EVT|PHASE|NIGHT|1|60", 0);
        gv_feed(&v, bye[i], 0);
        CHECK(strcmp(gv_phase(&v), "") == 0 && gv_poll_timeout(&v, 0) == -1);
    }
    /* dong thieu truong khong lam hong */
    gv_feed(&v, "EVT|PHASE|NIGHT", 0);
    gv_feed(&v, "EVT|DEATH", 0);
    CHECK(strcmp(gv_phase(&v), "") == 0);
}

/* Buoc 7: khoi RESYNC nap lai view tu dau */
static void test_gv_resync(void)
{
    GameView v;
    char out[1024];
    gv_init(&v);
    gv_feed(&v, "EVT|RESYNC|3|5|-|ann:ALIVE:-:ON,bob:ALIVE:-:OFF,cid:DEAD:SEER:OFF,"
                "dan:ALIVE:-:ON,eve:ALIVE:-:ON", 0);
    gv_feed(&v, "EVT|ROLE|WOLF|ann,dan", 0);
    gv_feed(&v, "EVT|WOLF_VOTE|ann|eve", 0);
    gv_feed(&v, "EVT|PHASE|NIGHT|2|8", 0);
    CHECK(gv_status(&v, 1000, out, sizeof out) == 1);
    CHECK(strcmp(out, "Pha NIGHT (ngay 2), con 7 s. Vai: WOLF (Soi: ann,dan). "
                      "Song: ann, bob (mat ket noi), dan, eve. Chet: cid") == 0);
    /* con 8 s: moc 30 va 10 da qua, khong nhac ngay; moc 5 van nhac */
    CHECK(gv_tick(&v, 0, out, sizeof out) == 0 && gv_poll_timeout(&v, 0) == 3000);

    gv_feed(&v, "EVT|PLAYER_BACK|bob", 0);
    gv_feed(&v, "EVT|PLAYER_DC|eve", 0);
    gv_feed(&v, "EVT|PLAYER_DC|la", 0);          /* khong co trong van */
    gv_status(&v, 0, out, sizeof out);
    CHECK(strstr(out, "Song: ann, bob, dan, eve (mat ket noi). Chet: cid") != NULL);

    /* nap de: khong con du lieu cua van cu */
    gv_feed(&v, "EVT|RESYNC|4|5|-|fay:ALIVE:-:ON,gus:ALIVE:-:ON,hal:ALIVE:-:ON,"
                "ivy:ALIVE:-:ON,jon:ALIVE:-:ON", 0);
    gv_status(&v, 0, out, sizeof out);
    CHECK(strcmp(out, "Pha - (ngay 0), con 0 s. Vai: ?. "
                      "Song: fay, gus, hal, ivy, jon. Chet: -") == 0);
    CHECK(gv_poll_timeout(&v, 0) == -1);
    /* van moi: khong giu co mat ket noi */
    gv_feed(&v, "EVT|PLAYER_DC|fay", 0);
    gv_feed(&v, "EVT|GAME_START|5|5|fay,gus,hal,ivy,jon", 0);
    gv_status(&v, 0, out, sizeof out);
    CHECK(strstr(out, "mat ket noi") == NULL);
}

static void test_gv_resync_bad(void)
{
    GameView v;
    char out[1024], line[MAX_LINE + 1];
    gv_init(&v);
    gv_feed(&v, "EVT|RESYNC", 0);
    gv_feed(&v, "EVT|RESYNC|1|5|-", 0);
    gv_feed(&v, "EVT|PLAYER_DC", 0);
    gv_feed(&v, "EVT|PLAYER_BACK", 0);
    CHECK(gv_status(&v, 0, out, sizeof out) == 0);
    gv_feed(&v, "EVT|RESYNC|1|5|-|", 0);
    gv_feed(&v, "EVT|RESYNC|1|5|-|,,:,:::,", 0);
    CHECK(v.n == 0);
    /* muc thieu truong hoac ten qua dai: bo muc do, giu muc dung */
    gv_feed(&v, "EVT|RESYNC|1|5|-|ann,bob:ALIVE,cid:ALIVE:-:ON,"
                "aaaaaaaaaaaaaaaaaaaaaaaaa:ALIVE:-:ON,dan:DEAD:WOLF:ON,eve:AL", 0);
    gv_status(&v, 0, out, sizeof out);
    CHECK(v.n == 2 && strstr(out, "Song: cid. Chet: dan") != NULL);
    /* 20 nguoi, ten dai nhat, deu mat ket noi */
    size_t m = (size_t)snprintf(line, sizeof line, "EVT|RESYNC|1|20|-|");
    for (int i = 0; i < 20; i++)
        m += (size_t)snprintf(line + m, sizeof line - m, "%sabcdefghijklmnopqr%02d:ALIVE:-:OFF",
                              i ? "," : "", i);
    gv_feed(&v, line, 0);
    gv_status(&v, 0, out, sizeof out);
    CHECK(v.n == MAX_PLAYERS);
    CHECK(strstr(out, "abcdefghijklmnopqr11 (mat ket noi). Chet: -") != NULL);
}

static void test_gv_tick(void)
{
    GameView v;
    char out[128];
    gv_init(&v);
    CHECK(gv_poll_timeout(&v, 0) == -1 && gv_tick(&v, 0, out, sizeof out) == 0);
    gv_feed(&v, "EVT|PHASE|NOMINATE|1|31", 0);
    CHECK(gv_poll_timeout(&v, 0) == 1000);
    CHECK(gv_tick(&v, 500, out, sizeof out) == 0);
    CHECK(gv_tick(&v, 1500, out, sizeof out) == 1 && strstr(out, "30") != NULL);
    CHECK(gv_tick(&v, 1500, out, sizeof out) == 0);
    CHECK(gv_tick(&v, 21500, out, sizeof out) == 1 && strstr(out, "10") != NULL);
    CHECK(gv_tick(&v, 26500, out, sizeof out) == 1 && strstr(out, "5") != NULL);
    CHECK(gv_poll_timeout(&v, 26500) == -1);

    /* moc >= do dai pha khong nhac; tre qua nhieu moc chi nhac 1 lan */
    gv_feed(&v, "EVT|PHASE|DEFENSE|1|30", 0);
    CHECK(gv_tick(&v, 0, out, sizeof out) == 0 && gv_poll_timeout(&v, 0) == 20000);
    CHECK(gv_tick(&v, 26000, out, sizeof out) == 1 && strstr(out, "5") != NULL);
    CHECK(gv_tick(&v, 26000, out, sizeof out) == 0);
    /* het han -> khong nhac */
    gv_feed(&v, "EVT|PHASE|DISCUSS|1|120", 0);
    CHECK(gv_tick(&v, 500000, out, sizeof out) == 0 && gv_poll_timeout(&v, 500000) == -1);
}

/* ---- client/history.c (Buoc 8) ---- */
static void test_history_format(void)
{
    char out[HISTORY_TEXT_MAX];
    setenv("TZ", "UTC0", 1);
    tzset();
    CHECK(history_format("OK|HISTORY|2|2:1797925502:VILLAGE:SEER:WIN:+3,"
                         "1:1797925439:WOLVES:VILLAGER:LOSE:0", out, sizeof out) == 1);
    CHECK(strcmp(out, "Lich su 2 van gan nhat:\n"
                      "  #2  2026-12-22 07:45  thang: VILLAGE  vai: SEER  WIN  +3\n"
                      "  #1  2026-12-22 07:43  thang: WOLVES  vai: VILLAGER  LOSE  0") == 0);
    CHECK(history_format("OK|HISTORY|0|", out, sizeof out) == 1);
    CHECK(strcmp(out, "Chua co van nao") == 0);
    /* ky tu dieu khien khong duoc toi terminal */
    CHECK(history_format("OK|HISTORY|1|1:0:VIL\x1bLAGE:SE\rER:WIN:+3", out, sizeof out) == 1);
    CHECK(strchr(out, '\x1b') == NULL && strchr(out, '\r') == NULL);
    CHECK(strstr(out, "thang: VIL?LAGE  vai: SE?ER") != NULL);
    unsetenv("TZ");
    tzset();
}

static void test_history_bad(void)
{
    static const char *const bad[] = {
        "", "OK", "OK|HISTORY", "OK|HISTORY|", "OK|HISTORY|1", "OK|HISTORY|0",
        "OK|HISTORY|1|", "OK|HISTORY|x|", "OK|HISTORY||", "OK|HISTORY|-1|",
        "OK|HISTORY|2|1:0:VILLAGE:SEER:WIN:+3",
        "OK|HISTORY|0|1:0:VILLAGE:SEER:WIN:+3",
        "OK|HISTORY|1|1:0:VILLAGE:SEER:WIN:+3,2:0:VILLAGE:SEER:WIN:+3",
        "OK|HISTORY|1|1:0:VILLAGE:SEER:WIN:+3,",
        "OK|HISTORY|1|1:0:VILLAGE:SEER:WIN",
        "OK|HISTORY|1|1:0:VILLAGE:SEER:WIN:+3:x",
        "OK|HISTORY|1|1:0:VILLAGE::WIN:+3",
        "OK|HISTORY|1|x:0:VILLAGE:SEER:WIN:+3",
        "OK|HISTORY|1|1:abc:VILLAGE:SEER:WIN:+3",
        "OK|HISTORY|1|1:99999999999999999999:VILLAGE:SEER:WIN:+3",
        "OK|HISTORY|1|1:9223372036854775807:VILLAGE:SEER:WIN:+3",
        "OK|HISTORY|1|1:0:VILLAGE:SEER:WIN:+3|x",
        "ERR|HISTORY|RATE_LIMIT|Gui qua nhanh", "OK|PROFILE|ann|0|0|0|0",
        "EVT|CHAT|ROOM|ann|OK|HISTORY|0|",
    };
    char out[HISTORY_TEXT_MAX];
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        int r = history_format(bad[i], out, sizeof out);
        if (r != 0) printf("  history nhan dong: %s\n", bad[i]);
        CHECK(r == 0);
    }
    /* out nho: tra 0, khong ghi qua bien (valgrind kiem tra) */
    static const size_t small[] = { 0, 1, 8, 30, 60 };
    for (size_t i = 0; i < sizeof small / sizeof small[0]; i++) {
        char *p = malloc(small[i] ? small[i] : 1);
        CHECK(p != NULL);
        if (p == NULL) continue;
        CHECK(history_format("OK|HISTORY|1|1:0:VILLAGE:SEER:WIN:+3", p, small[i]) == 0);
        free(p);
    }
}

static void test_history_longest(void)
{
    char line[MAX_LINE], out[HISTORY_TEXT_MAX];
    size_t m = (size_t)snprintf(line, sizeof line, "OK|HISTORY|%d|", HISTORY_SIZE);
    for (int i = 0; i < HISTORY_SIZE; i++)
        m += (size_t)snprintf(line + m, sizeof line - m,
                              "%s4294967295:9999999999:VILLAGE:VILLAGER:LOSE:+999999",
                              i ? "," : "");
    CHECK(history_format(line, out, sizeof out) == 1);
    CHECK(strstr(out, "Lich su 10 van gan nhat:") == out);
    CHECK(strlen(out) > 700 && strcmp(out + strlen(out) - 13, "LOSE  +999999") == 0);
}

/* ---- nguoi tren gian trong /status (Buoc 8) ---- */
static void test_gv_focus(void)
{
    GameView v;
    char out[1024];
    gv_init(&v);
    gv_feed(&v, "EVT|GAME_START|7|5|ann,bob,cid,dan,eve", 0);
    gv_feed(&v, "EVT|ROLE|WOLF|ann,bob", 0);
    gv_feed(&v, "EVT|PHASE|NOMINATE|1|30", 0);
    gv_feed(&v, "EVT|NOMINATE_RESULT|cid|ann:cid,bob:cid", 0);
    gv_feed(&v, "EVT|PHASE|DEFENSE|1|30", 0);
    gv_status(&v, 0, out, sizeof out);
    CHECK(strcmp(out, "Pha DEFENSE (ngay 1), con 30 s. Vai: WOLF (Soi: ann,bob). "
                      "Tren gian: cid. Song: ann, bob, cid, dan, eve. Chet: -") == 0);
    gv_feed(&v, "EVT|PHASE|FINAL_VOTE|1|20", 0);
    gv_status(&v, 0, out, sizeof out);
    CHECK(strstr(out, "). Tren gian: cid. Song:") != NULL);
    gv_feed(&v, "EVT|FINAL_RESULT|cid|1|2|SPARED|ann:HANG", 0);
    gv_feed(&v, "EVT|PHASE|NIGHT|2|60", 0);
    CHECK(v.focus[0] == '\0');
    gv_status(&v, 0, out, sizeof out);
    CHECK(strstr(out, "Tren gian") == NULL);
    /* khong ai len gian */
    gv_feed(&v, "EVT|NOMINATE_RESULT|-|", 0);
    gv_feed(&v, "EVT|PHASE|DEFENSE|2|30", 0);
    CHECK(v.focus[0] == '\0');
    gv_status(&v, 0, out, sizeof out);
    CHECK(strstr(out, "Tren gian") == NULL);
    /* dong thieu truong khong lam hong */
    gv_feed(&v, "EVT|NOMINATE_RESULT", 0);
    CHECK(v.focus[0] == '\0');

    /* van ket thuc */
    static const char *const end[] = { "EVT|PHASE|ENDED|2|0", "EVT|GAME_END|WOLVES",
                                       "OK|QUIT_GAME" };
    for (int i = 0; i < 3; i++) {
        gv_feed(&v, "EVT|NOMINATE_RESULT|dan|ann:dan", 0);
        gv_feed(&v, "EVT|PHASE|DEFENSE|2|30", 0);
        CHECK(strcmp(v.focus, "dan") == 0);
        gv_feed(&v, end[i], 0);
        CHECK(v.focus[0] == '\0');
    }
}

/* RESYNC: tam diem den truoc dong PHASE cho biet pha */
static void test_gv_focus_resync(void)
{
    static const struct { const char *focus, *phase; int shown; } c[] = {
        { "bob", "DEFENSE", 1 }, { "bob", "FINAL_VOTE", 1 }, { "bob", "HUNTER", 0 },
        { "-", "DEFENSE", 0 }, { "-", "NIGHT", 0 },
    };
    GameView v;
    char out[1024], line[256];
    for (size_t i = 0; i < sizeof c / sizeof c[0]; i++) {
        gv_init(&v);
        snprintf(line, sizeof line, "EVT|RESYNC|3|3|%s|ann:ALIVE:-:ON,bob:ALIVE:-:ON,"
                                    "cid:ALIVE:-:ON", c[i].focus);
        gv_feed(&v, line, 0);
        gv_feed(&v, "EVT|ROLE|SEER|-", 0);
        snprintf(line, sizeof line, "EVT|PHASE|%s|1|8", c[i].phase);
        gv_feed(&v, line, 0);
        gv_status(&v, 0, out, sizeof out);
        CHECK((strstr(out, "Vai: SEER. Tren gian: bob. Song:") != NULL) == c[i].shown);
        CHECK((strstr(out, "Tren gian") != NULL) == c[i].shown);
    }
    /* ten la tu mang: khong dua ky tu dieu khien ra terminal */
    gv_feed(&v, "EVT|NOMINATE_RESULT|b\x1bob|", 0);
    gv_feed(&v, "EVT|PHASE|DEFENSE|1|8", 0);
    gv_status(&v, 0, out, sizeof out);
    CHECK(strchr(out, '\x1b') == NULL && strstr(out, "Tren gian: b?ob.") != NULL);
}

static void test_vote_by_phase(void)
{
    char out[MAX_LINE + 1];
    size_t n = sizeof out;
    CHECK(cmd_translate("/vote bob", "NIGHT", out, n) == CL_SEND
          && strcmp(out, "WOLF_VOTE|bob") == 0);
    CHECK(cmd_translate("/vote bob", "NOMINATE", out, n) == CL_SEND
          && strcmp(out, "NOMINATE|bob") == 0);
    CHECK(cmd_translate("/vote bob", "", out, n) == CL_SEND && strcmp(out, "NOMINATE|bob") == 0);
    CHECK(cmd_translate("/skip", "WITCH", out, n) == CL_SEND && strcmp(out, "WITCH_SKIP") == 0);
    CHECK(cmd_translate("/skip", "NOMINATE", out, n) == CL_SEND
          && strcmp(out, "NOMINATE_SKIP") == 0);
    CHECK(cmd_translate("/skip", "", out, n) == CL_SEND && strcmp(out, "NOMINATE_SKIP") == 0);
    CHECK(cmd_translate("/status", "NIGHT", out, n) == CL_STATUS && out[0] == '\0');
    CHECK(cmd_translate("/status x", "", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/vote", "NIGHT", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/skip x", "WITCH", out, n) == CL_LOCAL_ERR);
    CHECK(cmd_translate("/help", "", out, n) == CL_NONE && strstr(out, "/vote")
          && strstr(out, "/skip") && strstr(out, "/status"));
}

static void test_ui_colors(void)
{
    CHECK(strcmp(ui_color_of("EVT|CHAT|PUBLIC|ann|hi"), "") == 0);
    CHECK(strcmp(ui_color_of("EVT|CHAT|WOLF|ann|hi"), "\x1b[31m") == 0);
    CHECK(strcmp(ui_color_of("EVT|CHAT|DEAD|ann|hi"), "\x1b[90m") == 0);
    CHECK(strcmp(ui_color_of("EVT|CHAT|ROOM|ann|hi"), "\x1b[36m") == 0);
    CHECK(strcmp(ui_color_of("EVT|PHASE|NIGHT|1|60"), "\x1b[33m") == 0);
    CHECK(strcmp(ui_color_of("OK|CHAT"), "\x1b[32m") == 0);
}

int main(void)
{
    test_time_scale();
    test_lb_crlf_boundary();
    test_lb_stop_too_long();
    test_lb_two_in_one();
    test_lb_split_three();
    test_lb_crlf();
    test_lb_empty_lines();
    test_lb_exact_max();
    test_lb_too_long();
    test_lb_too_long_split();
    test_lb_partial_kept();
    test_lb_stop();
    test_split_basic();
    test_split_rest();
    test_split_empty_fields();
    test_split_no_sep();
    test_split_edge();
    test_find_cmd();
    test_cmd_translate();
    test_cmd_translate_account();
    test_cmd_translate_room();
    test_online_acc();
    test_cmd_translate_game();
    test_game_cmd_table();
    test_client_matches_protocol();
    test_roles();
    test_cmd_translate_max_line();
    test_gv_feed();
    test_gv_resync();
    test_gv_resync_bad();
    test_gv_tick();
    test_vote_by_phase();
    test_ui_colors();
    test_history_format();
    test_history_bad();
    test_history_longest();
    test_gv_focus();
    test_gv_focus_resync();

    printf("test_protocol: %d/%d PASS\n", g_checks - g_fails, g_checks);
    return g_fails ? 1 : 0;
}
