/* Handler lenh trong van: START, QUIT_GAME, CHAT va cac hanh dong dem/ngay.
 * user luon lay tu phien; truong client gui chi la doi tuong cua lenh.
 * Moi lan tu choi lenh trong van -> ERR + log ACCESS_DENIED (muc 7). */
#include "game_cmd.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "../common/util.h"
#include "game_flow.h"
#include "net.h"
#include "room.h"
#include "session.h"

static const char *cmd_name(CmdId id) { return proto_cmd_info(id)->name; }

static const char *owner_err_text(RoomErr e)
{
    switch (e) {
    case RM_NOT_IN_ROOM: return "Ban chua o phong nao";
    case RM_NOT_OWNER:   return "Chi chu phong moi lam duoc";
    case RM_PLAYING:     return "Phong dang choi";
    default:             return "Loi phong";
    }
}

static void send_err(int cid, CmdId id, const char *code, const char *msg)
{
    net_sendf(cid, "ERR|%s|%s|%s", cmd_name(id), code, msg);
}

/* GameErr -> ma loi giao thuc (mot bang duy nhat). */
static const struct { const char *code, *msg; } GERR[] = {
    [GE_OK]          = { "",              "" },
    [GE_NOT_IN_GAME] = { E_NOT_IN_GAME,   "Ban khong o van nao" },
    [GE_DEAD]        = { E_DEAD,          "Ban da chet" },
    [GE_WRONG_PHASE] = { E_WRONG_PHASE,   "Khong dung pha" },
    [GE_WRONG_ROLE]  = { E_WRONG_ROLE,    "Vai cua ban khong lam duoc viec nay" },
    [GE_ALREADY]     = { E_ALREADY_ACTED, "Ban da hanh dong roi" },
    [GE_NO_POTION]   = { E_NO_POTION,     "Binh da dung het" },
    [GE_NO_BITE]     = { E_NO_BITE,       "Dem nay khong ai bi can" },
    [GE_BAD_TARGET]  = { E_BAD_TARGET,    "Doi tuong khong hop le" },
};

static void deny(int cid, CmdId id, const char *code, const char *msg)
{
    send_err(cid, id, code, msg);
    session_log(cid, "ACCESS_DENIED", "%s %s", cmd_name(id), code);
}

static void deny_ge(int cid, CmdId id, GameErr e) { deny(cid, id, GERR[e].code, GERR[e].msg); }

/* Gioi han toc do CHAT/WOLF_VOTE/HISTORY: 1 = da tu choi. Khong phai ACCESS_DENIED;
 * server.log chi ghi lan dau cua moi dot. */
int cmd_rate_limited(int cid, CmdId id)
{
    if (session_rate_ok(cid, util_now_ms())) return 0;
    send_err(cid, id, E_RATE_LIMIT, "Gui qua nhanh, thu lai sau");
    if (session_rate_first_refusal(cid)) session_log(cid, "RATE_LIMIT", "%s", cmd_name(id));
    return 1;
}

/* Van + ghe cua nguoi gui; khong o van -> NOT_IN_GAME. */
typedef struct { Game *g; int rid, me; } Ctx;

static int get_ctx(int cid, CmdId id, Ctx *c)
{
    const char *me = session_user(cid);
    c->g = flow_game_of(me, &c->rid);
    if (c->g == NULL) {
        deny_ge(cid, id, GE_NOT_IN_GAME);
        return -1;
    }
    c->me = game_find(c->g, me);
    return 0;
}

/* Ten doi tuong -> ghe; khong co trong van -> BAD_TARGET. */
static int get_target(int cid, CmdId id, const Ctx *c, const char *name)
{
    int t = game_find(c->g, name);
    if (t < 0) deny_ge(cid, id, GE_BAD_TARGET);
    return t;
}

/* Hanh dong hop le: OK cho nguoi gui, roi cho pha xong som neu du. */
static void accepted(int cid, int rid, const char *okline)
{
    net_send_line(cid, okline);
    flow_after_action(rid);
}

/* ---- START, QUIT_GAME ---- */
/* Kiem tra: chu phong WAITING -> du nguoi -> moi thanh vien dang co phien. */
void cmd_start(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    const char *me = session_user(cid);
    RoomErr e = room_owner_check(me, cmd_name(CMD_START));
    if (e != RM_OK) {
        send_err(cid, CMD_START, room_err_code(e), owner_err_text(e));
        return;
    }
    int rid = room_of(me);
    const Room *r = room_get(rid);
    if (r == NULL || r->n < MIN_PLAYERS) {
        send_err(cid, CMD_START, E_NOT_ENOUGH_PLAYERS, "Can tu 5 den 12 nguoi");
        return;
    }
    for (int i = 0; i < r->n; i++)
        if (session_find(r->members[i]) < 0) {
            send_err(cid, CMD_START, E_PLAYER_OFFLINE, "Co nguoi dang mat ket noi");
            return;
        }
    uint64_t seed = 0;
    if (util_random_bytes(&seed, sizeof seed) != 0 || flow_start(rid, seed) != 0) {
        send_err(cid, CMD_START, E_INTERNAL, "Khong bat dau duoc van");
        return;
    }
    net_sendf(cid, "OK|%s", cmd_name(CMD_START));
}

void cmd_quit_game(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    const char *me = session_user(cid);
    int rid = 0;
    if (flow_game_of(me, &rid) == NULL) {
        deny_ge(cid, CMD_QUIT_GAME, GE_NOT_IN_GAME);
        return;
    }
    session_log(cid, "QUIT_GAME", "room=%d", rid);
    flow_quit(me);
    room_leave(me);
    net_sendf(cid, "OK|%s", cmd_name(CMD_QUIT_GAME));
}

/* ---- hanh dong co 1 doi tuong: OK|<CMD>|<doi tuong> ---- */
typedef GameErr (*target_fn)(Game *g, int a, int t);

/* what: phan giua cua dong log van "<nguoi> <what> <doi tuong>" */
static void target_cmd(int cid, CmdId id, const char *name, target_fn fn, const char *what)
{
    Ctx c;
    int t;
    if (get_ctx(cid, id, &c) < 0 || (t = get_target(cid, id, &c, name)) < 0) return;
    GameErr e = fn(c.g, c.me, t);
    if (e != GE_OK) {
        deny_ge(cid, id, e);
        return;
    }
    flow_note(c.rid, "%s %s %s", c.g->p[c.me].name, what, c.g->p[t].name);
    char line[96];
    snprintf(line, sizeof line, "OK|%s|%s", cmd_name(id), c.g->p[t].name);
    accepted(cid, c.rid, line);
}

void cmd_guard(int cid, char **f, int nf)
{
    (void)nf;
    target_cmd(cid, CMD_GUARD, f[1], game_guard, "(GUARD) bao ve");
}

void cmd_witch_poison(int cid, char **f, int nf)
{
    (void)nf;
    target_cmd(cid, CMD_WITCH_POISON, f[1], game_witch_poison, "(WITCH) dau doc");
}

void cmd_nominate(int cid, char **f, int nf)
{
    (void)nf;
    target_cmd(cid, CMD_NOMINATE, f[1], game_nominate, "de cu");
}

void cmd_shoot(int cid, char **f, int nf)
{
    (void)nf;
    target_cmd(cid, CMD_SHOOT, f[1], game_shoot, "(HUNTER) ban");
}

/* Soi can: OK cho nguoi gui, EVT|WOLF_VOTE|<soi>|<muc tieu> cho moi Soi con song. */
void cmd_wolf_vote(int cid, char **f, int nf)
{
    (void)nf;
    Ctx c;
    int t;
    if (get_ctx(cid, CMD_WOLF_VOTE, &c) < 0 || cmd_rate_limited(cid, CMD_WOLF_VOTE)) return;
    if ((t = get_target(cid, CMD_WOLF_VOTE, &c, f[1])) < 0) return;
    GameErr e = game_wolf_vote(c.g, c.me, t);
    if (e != GE_OK) {
        deny_ge(cid, CMD_WOLF_VOTE, e);
        return;
    }
    if (flow_vote_changed(c.rid, c.me, t))
        flow_note_vote(c.rid, "%s (%s) chon can %s", c.g->p[c.me].name,
                       game_role_name(c.g->p[c.me].role), c.g->p[t].name);
    char ok[96], evt[96];
    int wolves[MAX_PLAYERS], k = 0;
    snprintf(ok, sizeof ok, "OK|%s|%s", cmd_name(CMD_WOLF_VOTE), c.g->p[t].name);
    snprintf(evt, sizeof evt, "EVT|%s|%s|%s", EV_WOLF_VOTE, c.g->p[c.me].name, c.g->p[t].name);
    for (int i = 0; i < c.g->n; i++)
        if (c.g->p[i].alive && game_is_wolf(c.g->p[i].role)) wolves[k++] = i;
    net_send_line(cid, ok);
    for (int i = 0; i < k; i++) flow_send_private(c.rid, wolves[i], evt, 0);
    flow_after_action(c.rid);
}

/* ---- soi: ket qua OK chi cho nguoi soi, luu lai cho RESYNC (quyet dinh 13) ---- */
typedef GameErr (*peek_fn)(Game *g, int a, int t, int *yes);

static void peek_cmd(int cid, CmdId id, const char *name, peek_fn fn,
                     const char *yes_s, const char *no_s)
{
    Ctx c;
    int t, yes = 0;
    if (get_ctx(cid, id, &c) < 0 || (t = get_target(cid, id, &c, name)) < 0) return;
    GameErr e = fn(c.g, c.me, t, &yes);
    if (e != GE_OK) {
        deny_ge(cid, id, e);
        return;
    }
    flow_note(c.rid, "%s (%s) soi %s: %s", c.g->p[c.me].name,
              game_role_name(c.g->p[c.me].role), c.g->p[t].name, yes ? yes_s : no_s);
    char line[96];
    snprintf(line, sizeof line, "OK|%s|%s|%s", cmd_name(id), c.g->p[t].name, yes ? yes_s : no_s);
    flow_send_private(c.rid, c.me, line, 1);
    flow_after_action(c.rid);
}

void cmd_see(int cid, char **f, int nf)
{
    (void)nf;
    peek_cmd(cid, CMD_SEE, f[1], game_see, SEE_WOLF, SEE_NOT_WOLF);
}

void cmd_wolfseer(int cid, char **f, int nf)
{
    (void)nf;
    peek_cmd(cid, CMD_WOLFSEER, f[1], game_wolfseer, WSEE_SEER, WSEE_NOT_SEER);
}

/* ---- hanh dong khong doi tuong ---- */
typedef GameErr (*plain_fn)(Game *g, int a);

static GameErr nominate_skip(Game *g, int a) { return game_nominate(g, a, -1); }

static void plain_cmd(int cid, CmdId id, plain_fn fn, const char *what)
{
    Ctx c;
    if (get_ctx(cid, id, &c) < 0) return;
    GameErr e = fn(c.g, c.me);
    if (e != GE_OK) {
        deny_ge(cid, id, e);
        return;
    }
    char line[96];
    if (id == CMD_WITCH_SAVE) { /* cuu thanh cong -> bite la nguoi con song */
        const char *saved = c.g->p[c.g->bite].name;
        flow_note(c.rid, "%s %s %s", c.g->p[c.me].name, what, saved);
        snprintf(line, sizeof line, "OK|%s|%s", cmd_name(id), saved);
    } else {
        flow_note(c.rid, "%s %s", c.g->p[c.me].name, what);
        snprintf(line, sizeof line, "OK|%s", cmd_name(id));
    }
    accepted(cid, c.rid, line);
}

void cmd_witch_save(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    plain_cmd(cid, CMD_WITCH_SAVE, game_witch_save, "(WITCH) cuu");
}

void cmd_witch_skip(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    plain_cmd(cid, CMD_WITCH_SKIP, game_witch_skip, "(WITCH) bo qua");
}

void cmd_nominate_skip(int cid, char **f, int nf)
{
    (void)f;
    (void)nf;
    plain_cmd(cid, CMD_NOMINATE_SKIP, nominate_skip, "bo phieu trang");
}

/* FINAL|HANG/SPARE (khong phan biet hoa thuong); gia tri khac -> BAD_VALUE. */
void cmd_final(int cid, char **f, int nf)
{
    (void)nf;
    Ctx c;
    if (get_ctx(cid, CMD_FINAL, &c) < 0) return;
    int fv = strcasecmp(f[1], FINAL_HANG) == 0 ? FV_HANG
           : strcasecmp(f[1], FINAL_SPARE) == 0 ? FV_SPARE : FV_NONE;
    if (fv == FV_NONE) {
        deny(cid, CMD_FINAL, E_BAD_VALUE, "Chi nhan HANG hoac SPARE");
        return;
    }
    GameErr e = game_final(c.g, c.me, fv);
    if (e != GE_OK) {
        deny_ge(cid, CMD_FINAL, e);
        return;
    }
    const char *vote = fv == FV_HANG ? FINAL_HANG : FINAL_SPARE;
    flow_note(c.rid, "%s bo phieu %s", c.g->p[c.me].name, vote);
    char line[64];
    snprintf(line, sizeof line, "OK|%s|%s", cmd_name(CMD_FINAL), vote);
    accepted(cid, c.rid, line);
}

/* ---- CHAT (quyet dinh 4, 9) ---- */
static int blank(const char *s)
{
    for (; *s; s++)
        if (*s != ' ' && *s != '\t') return 0;
    return 1;
}

/* Dong bi cat o cuoi bo dem: bo ky tu UTF-8 do dang cuoi cung. */
static void trim_utf8(char *s, size_t cap)
{
    size_t end = strlen(s);
    if (end + 1 < cap) return;
    size_t k = end;
    while (k > 0 && ((unsigned char)s[k - 1] & 0xC0) == 0x80) k--;
    if (k == 0) return;
    unsigned char lead = (unsigned char)s[k - 1];
    size_t need = lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
    if (end - (k - 1) < need) s[k - 1] = '\0';
}

static const char *chan_name(ChatChan ch)
{
    switch (ch) {
    case CH_WOLF: return CHAN_WOLF;
    case CH_DEAD: return CHAN_DEAD;
    default:      return CHAN_PUBLIC;
    }
}

/* Cong khai: moi nguoi choi con trong phong; Soi: Soi con song; nguoi chet: nguoi chet. */
static void send_chan(int rid, const Game *g, ChatChan ch, const char *line)
{
    if (ch == CH_PUBLIC) {
        flow_send_players(rid, line);
        return;
    }
    int to[MAX_PLAYERS], k = 0;
    for (int i = 0; i < g->n; i++) {
        int alive = g->p[i].alive;
        if (ch == CH_WOLF ? (alive && game_is_wolf(g->p[i].role)) : !alive) to[k++] = i;
    }
    for (int i = 0; i < k; i++) flow_send_private(rid, to[i], line, 0);
}

/* Phong WAITING: moi thanh vien (chep cid truoc khi gui). */
static void send_room(int rid, const char *line)
{
    const Room *r = room_get(rid);
    int cids[MAX_PLAYERS], k = 0;
    for (int i = 0; r != NULL && i < r->n; i++) {
        int cid = session_find(r->members[i]);
        if (cid >= 0) cids[k++] = cid;
    }
    for (int i = 0; i < k; i++) net_send_line(cids[i], line);
}

void cmd_chat(int cid, char **f, int nf)
{
    (void)nf;
    if (cmd_rate_limited(cid, CMD_CHAT)) return;      /* truoc moi kiem tra khac */
    const char *me = session_user(cid);
    int rid = room_of(me), grid = 0;
    if (rid <= 0) {
        send_err(cid, CMD_CHAT, E_NOT_IN_ROOM, "Ban chua o phong nao");
        return;
    }
    if (blank(f[1])) {
        send_err(cid, CMD_CHAT, E_BAD_VALUE, "Noi dung rong");
        return;
    }
    char line[MAX_LINE + 1];
    Game *g = flow_game_of(me, &grid);
    const Room *r = room_get(rid);
    ChatChan ch = g ? game_chat_channel(g, game_find(g, me)) : CH_NONE;
    if (g == NULL && r != NULL && r->state == ROOM_WAITING) {
        snprintf(line, sizeof line, "EVT|%s|%s|%s|%s", EV_CHAT, CHAN_ROOM, me, f[1]);
        trim_utf8(line, sizeof line);
        send_room(rid, line);
    } else if (ch == CH_NONE) {
        deny(cid, CMD_CHAT, E_WRONG_CHANNEL, "Luc nay ban khong chat duoc");
        return;
    } else {
        snprintf(line, sizeof line, "EVT|%s|%s|%s|%s", EV_CHAT, chan_name(ch), me, f[1]);
        trim_utf8(line, sizeof line);
        send_chan(grid, g, ch, line);
    }
    net_sendf(cid, "OK|%s", cmd_name(CMD_CHAT));
}
