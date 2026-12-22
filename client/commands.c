/* Bang lenh go tay cua client. */
#include "commands.h"

#include <stdio.h>
#include <string.h>

#include "../common/config.h"
#include "../common/protocol.h"

static const char HELP_TEXT[] =
    "Lenh: /ping  /raw <dong giao thuc>  /help  /exit (thoat)\n"
    "      /exit giua van: giu cho 90 giay, qua han tinh la thua\n"
    "Tai khoan: /register <ten> <mk>  /login <ten> <mk>  /logout\n"
    "           /chpass <mk cu> <mk moi>  /profile [ten]  /top  /online  /history\n"
    "Phong: /rooms  /create <ten phong>  /info  /roles  /leave\n"
    "       /join <id>  /cancel  /accept <ten>  /reject <ten>\n"
    "       /invite <ten>  /agree <id>  /decline <id>  /kick <ten>\n"
    "       /role <vai> on|off\n"
    "Trong van: /start  /bite <ten>  /wsee <ten>  /see <ten>  /guard <ten>\n"
    "           /save  /poison <ten>  /pass  /nominate <ten>  /noone\n"
    "           /hang  /spare  /shoot <ten>  /quit (roi van)\n"
    "           /vote <ten>  /skip (theo pha)  /status\n"
    "Dong khong bat dau bang '/' duoc gui thanh CHAT.";

/* Ghi thong bao vao out, tra ve act. */
static ClAction say(ClAction act, char *out, size_t outsz, const char *msg)
{
    if (outsz > 0) snprintf(out, outsz, "%s", msg);
    return act;
}

/* Ghep prefix+body vao out. Vuot MAX_LINE hoac khong vua out -> CL_LOCAL_ERR,
 * khong bao gio gui dong bi cat. */
static ClAction emit(char *out, size_t outsz, const char *prefix, const char *body)
{
    size_t need = strlen(prefix) + strlen(body);
    if (need > MAX_LINE || need >= outsz)
        return say(CL_LOCAL_ERR, out, outsz, "Dong qua dai, khong gui");
    snprintf(out, outsz, "%s%s", prefix, body);
    return CL_SEND;
}

/* So ten lenh: word = phan sau '/' toi dau cach dau tien (wlen byte). */
static int is_cmd(const char *word, size_t wlen, const char *name)
{
    return strlen(name) == wlen && memcmp(word, name, wlen) == 0;
}

/* Bang lenh chung (tai khoan + phong): ten go -> dong giao thuc, so tham
 * so min..max. tail=1: lay ca phan con lai cua dong lam 1 tham so.
 * proto co the kem san truong co dinh (FINAL|HANG). */
typedef struct {
    const char *name, *proto, *usage;
    int min_args, max_args;
    int tail;
} AcctCmd;

static const AcctCmd ACCT_CMDS[] = {
    { "register", "REGISTER",    "Dung: /register <ten> <mat khau>", 2, 2, 0 },
    { "login",    "LOGIN",       "Dung: /login <ten> <mat khau>",    2, 2, 0 },
    { "logout",   "LOGOUT",      "Dung: /logout",                    0, 0, 0 },
    { "chpass",   "CHPASS",      "Dung: /chpass <mat khau cu> <mat khau moi>", 2, 2, 0 },
    { "profile",  "PROFILE",     "Dung: /profile [ten]",             0, 1, 0 },
    { "top",      "LEADERBOARD", "Dung: /top",                       0, 0, 0 },
    { "online",   "ONLINE",      "Dung: /online",                    0, 0, 0 },
    { "history",  "HISTORY",     "Dung: /history",                   0, 0, 0 },
    { "rooms",    "ROOM_LIST",   "Dung: /rooms",                     0, 0, 0 },
    { "create",   "ROOM_CREATE", "Dung: /create <ten phong>",        1, 1, 1 },
    { "info",     "ROOM_INFO",   "Dung: /info",                      0, 0, 0 },
    { "roles",    "ROOM_INFO",   "Dung: /roles",                     0, 0, 0 },
    { "leave",    "ROOM_LEAVE",  "Dung: /leave",                     0, 0, 0 },
    { "join",     "JOIN_REQ",    "Dung: /join <id phong>",           1, 1, 0 },
    { "cancel",   "JOIN_CANCEL", "Dung: /cancel",                    0, 0, 0 },
    { "accept",   "JOIN_ACCEPT", "Dung: /accept <ten>",              1, 1, 0 },
    { "reject",   "JOIN_REJECT", "Dung: /reject <ten>",              1, 1, 0 },
    { "invite",   "INVITE",      "Dung: /invite <ten>",              1, 1, 0 },
    { "agree",    "INVITE_ACCEPT", "Dung: /agree <id phong>",        1, 1, 0 },
    { "decline",  "INVITE_REJECT", "Dung: /decline <id phong>",      1, 1, 0 },
    { "kick",     "KICK",        "Dung: /kick <ten>",                1, 1, 0 },
    { "role",     "ROLESET",     "Dung: /role <vai> on|off",         2, 2, 0 },
    { "start",    "START",       "Dung: /start",                     0, 0, 0 },
    { "bite",     "WOLF_VOTE",   "Dung: /bite <ten>",                1, 1, 0 },
    { "wsee",     "WOLFSEER",    "Dung: /wsee <ten>",                1, 1, 0 },
    { "see",      "SEE",         "Dung: /see <ten>",                 1, 1, 0 },
    { "guard",    "GUARD",       "Dung: /guard <ten>",               1, 1, 0 },
    { "save",     "WITCH_SAVE",  "Dung: /save",                      0, 0, 0 },
    { "poison",   "WITCH_POISON", "Dung: /poison <ten>",             1, 1, 0 },
    { "pass",     "WITCH_SKIP",  "Dung: /pass",                      0, 0, 0 },
    { "nominate", "NOMINATE",    "Dung: /nominate <ten>",            1, 1, 0 },
    { "noone",    "NOMINATE_SKIP", "Dung: /noone",                   0, 0, 0 },
    { "hang",     "FINAL|HANG",  "Dung: /hang",                      0, 0, 0 },
    { "spare",    "FINAL|SPARE", "Dung: /spare",                     0, 0, 0 },
    { "shoot",    "SHOOT",       "Dung: /shoot <ten>",               1, 1, 0 },
    { "quit",     "QUIT_GAME",   "Dung: /quit",                      0, 0, 0 },
};

#define MAX_ACCT_ARGS 2

/* Tach arg theo dau cach vao toks (toi da MAX_ACCT_ARGS+1 de bat thua).
 * Tra so token. */
static int split_args(const char *arg, const char *toks[], size_t lens[])
{
    int n = 0;
    while (*arg != '\0') {
        while (*arg == ' ') arg++;
        if (*arg == '\0') break;
        size_t l = strcspn(arg, " ");
        if (n <= MAX_ACCT_ARGS) { toks[n] = arg; lens[n] = l; }
        n++;
        arg += l;
    }
    return n;
}

static ClAction do_acct(const AcctCmd *c, const char *arg, char *out, size_t outsz)
{
    const char *toks[MAX_ACCT_ARGS + 1];
    size_t lens[MAX_ACCT_ARGS + 1];
    int n;
    if (c->tail) {
        /* 1 tham so = ca phan con lai, bo cach cuoi dong */
        size_t l = strlen(arg);
        while (l > 0 && arg[l - 1] == ' ') l--;
        toks[0] = arg;
        lens[0] = l;
        n = l > 0 ? 1 : 0;
    } else {
        n = split_args(arg, toks, lens);
    }
    if (n < c->min_args || n > c->max_args) return say(CL_LOCAL_ERR, out, outsz, c->usage);

    char body[MAX_LINE + 1];
    size_t pos = 0;
    body[0] = '\0';
    for (int i = 0; i < n; i++) {
        if (memchr(toks[i], '|', lens[i]) != NULL)
            return say(CL_LOCAL_ERR, out, outsz, "Tham so khong duoc chua dau '|'");
        int w = snprintf(body + pos, sizeof body - pos, "|%.*s", (int)lens[i], toks[i]);
        if (w < 0 || (size_t)w >= sizeof body - pos)
            return say(CL_LOCAL_ERR, out, outsz, "Dong qua dai, khong gui");
        pos += (size_t)w;
    }
    return emit(out, outsz, c->proto, body);
}

/* Lenh doi theo pha: /vote, /skip. */
static ClAction do_by_phase(int vote, const char *phase, const char *arg,
                            char *out, size_t outsz)
{
    GamePhase when = vote ? PHASE_NIGHT : PHASE_WITCH;
    int match = phase != NULL && strcmp(phase, proto_phase_name(when)) == 0;
    AcctCmd c = { "skip", match ? "WITCH_SKIP" : "NOMINATE_SKIP", "Dung: /skip", 0, 0, 0 };
    if (vote)
        c = (AcctCmd){ "vote", match ? "WOLF_VOTE" : "NOMINATE", "Dung: /vote <ten>", 1, 1, 0 };
    return do_acct(&c, arg, out, outsz);
}

ClAction cmd_translate(const char *input, const char *phase, char *out, size_t outsz)
{
    if (outsz > 0) out[0] = '\0';
    if (input == NULL || input[0] == '\0') return CL_NONE;
    if (input[0] != '/') return emit(out, outsz, "CHAT|", input);

    const char *word = input + 1;
    size_t wlen = strcspn(word, " ");
    const char *arg = word + wlen;
    while (*arg == ' ') arg++;

    if (is_cmd(word, wlen, "ping")) return emit(out, outsz, "PING", "");
    if (is_cmd(word, wlen, "exit")) return CL_QUIT;
    if (is_cmd(word, wlen, "vote")) return do_by_phase(1, phase, arg, out, outsz);
    if (is_cmd(word, wlen, "skip")) return do_by_phase(0, phase, arg, out, outsz);
    if (is_cmd(word, wlen, "status")) {
        if (*arg != '\0') return say(CL_LOCAL_ERR, out, outsz, "Dung: /status");
        return CL_STATUS;
    }
    if (is_cmd(word, wlen, "help")) return say(CL_NONE, out, outsz, HELP_TEXT);
    if (is_cmd(word, wlen, "raw")) {
        if (*arg == '\0') return say(CL_LOCAL_ERR, out, outsz, "Dung: /raw <dong giao thuc>");
        return emit(out, outsz, "", arg);
    }
    for (size_t i = 0; i < sizeof ACCT_CMDS / sizeof ACCT_CMDS[0]; i++)
        if (is_cmd(word, wlen, ACCT_CMDS[i].name))
            return do_acct(&ACCT_CMDS[i], arg, out, outsz);
    return say(CL_LOCAL_ERR, out, outsz, "Lenh khong ro, go /help");
}
