/* Theo doi van o client. */
#include "game_view.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../common/protocol.h"

static const int MARKS_S[] = { 30, 10, 5 };
#define N_MARKS ((int)(sizeof MARKS_S / sizeof MARKS_S[0]))

void gv_init(GameView *v)
{
    memset(v, 0, sizeof *v);
}

const char *gv_phase(const GameView *v)
{
    return v->phase;
}

/* EVT|GAME_START|<id>|<n>|u1,u2,... */
static void on_start(GameView *v, const char *list)
{
    gv_init(v);
    while (*list != '\0' && v->n < MAX_PLAYERS) {
        size_t l = strcspn(list, ",");
        snprintf(v->name[v->n], sizeof v->name[0], "%.*s", (int)l, list);
        v->n++;
        list += l;
        if (*list == ',') list++;
    }
}

/* Pha co nguoi tren gian. */
static int has_nominee(const GameView *v)
{
    return strcmp(v->phase, proto_phase_name(PHASE_DEFENSE)) == 0
        || strcmp(v->phase, proto_phase_name(PHASE_FINAL_VOTE)) == 0;
}

/* Nguoi tren gian (hoac tho san trong RESYNC); "-" = khong co. Ten in ra terminal
 * nen loc ky tu dieu khien. */
static void set_focus(GameView *v, const char *user)
{
    snprintf(v->focus, sizeof v->focus, "%s", strcmp(user, "-") == 0 ? "" : user);
    for (char *p = v->focus; *p != '\0'; p++)
        if ((unsigned char)*p < 0x20 || *p == 0x7f) *p = '?';
}

/* EVT|PHASE|<pha>|<ngay>|<giay>. Moc >= do dai pha thi khong nhac. */
static void on_phase(GameView *v, const char *phase, const char *day,
                     const char *secs, long long now_ms)
{
    long s = strtol(secs, NULL, 10);
    if (strcmp(phase, proto_phase_name(PHASE_ENDED)) == 0) phase = "";
    snprintf(v->phase, sizeof v->phase, "%s", phase);
    if (!has_nominee(v)) v->focus[0] = '\0';
    v->day = (int)strtol(day, NULL, 10);
    v->deadline_ms = now_ms + (long long)s * 1000;
    v->reminded = 0;
    for (int i = 0; i < N_MARKS; i++)
        if (MARKS_S[i] >= s) v->reminded |= 1u << i;
}

/* EVT|RESYNC|...|<u>:<ALIVE/DEAD>:<vai/->:<ON/OFF>,... Muc sai dang: bo qua muc do. */
static void on_resync(GameView *v, const char *list)
{
    gv_init(v);
    while (*list != '\0' && v->n < MAX_PLAYERS) {
        char item[64], name[USERNAME_MAX + 1], state[8], conn[8];
        size_t l = strcspn(list, ",");
        snprintf(item, sizeof item, "%.*s", (int)l, list);
        if (sscanf(item, "%20[^:]:%7[^:]:%*[^:]:%7s", name, state, conn) == 3) {
            snprintf(v->name[v->n], sizeof v->name[0], "%s", name);
            v->dead[v->n] = strcmp(state, VAL_DEAD) == 0;
            v->off[v->n] = strcmp(conn, VAL_OFF) == 0;
            v->n++;
        }
        list += l;
        if (*list == ',') list++;
    }
}

/* Dat co (dead / off) cua user; ten la: bo qua. */
static void set_flag(const GameView *v, int flag[], const char *user, int val)
{
    for (int i = 0; i < v->n; i++)
        if (strcmp(v->name[i], user) == 0) flag[i] = val;
}

/* Phan hoi cho biet minh da ra khoi van. */
static int left_game(const char *cmd)
{
    return strcmp(cmd, proto_cmd_info(CMD_QUIT_GAME)->name) == 0
        || strcmp(cmd, proto_cmd_info(CMD_ROOM_LEAVE)->name) == 0
        || strcmp(cmd, proto_cmd_info(CMD_LOGOUT)->name) == 0;
}

void gv_feed(GameView *v, const char *line, long long now_ms)
{
    char copy[MAX_LINE + 1];
    char *f[PROTO_MAX_FIELDS];
    snprintf(copy, sizeof copy, "%s", line);
    int n = proto_split(copy, f, PROTO_MAX_FIELDS);
    if (n < 2) return;
    if (strcmp(f[0], "OK") == 0) {
        if (left_game(f[1])) gv_init(v);
        return;
    }
    if (strcmp(f[0], "EVT") != 0) return;
    const char *ev = f[1];
    if (strcmp(ev, EV_GAME_START) == 0 && n >= 5) {
        on_start(v, f[4]);
    } else if (strcmp(ev, EV_ROLE) == 0 && n >= 4) {
        snprintf(v->role, sizeof v->role, "%s", f[2]);
        snprintf(v->mates, sizeof v->mates, "%s", strcmp(f[3], "-") == 0 ? "" : f[3]);
    } else if (strcmp(ev, EV_PHASE) == 0 && n >= 5) {
        on_phase(v, f[2], f[3], f[4], now_ms);
    } else if (strcmp(ev, EV_DEATH) == 0 && n >= 3) {
        set_flag(v, v->dead, f[2], 1);
    } else if (strcmp(ev, EV_RESYNC) == 0 && n >= 6) {
        on_resync(v, f[5]);
        set_focus(v, f[4]);             /* sau on_resync: ham do xoa view */
    } else if (strcmp(ev, EV_NOMINATE_RESULT) == 0 && n >= 3) {
        set_focus(v, f[2]);             /* den truoc dong PHASE|DEFENSE */
    } else if (strcmp(ev, EV_PLAYER_DC) == 0 && n >= 3) {
        set_flag(v, v->off, f[2], 1);
    } else if (strcmp(ev, EV_PLAYER_BACK) == 0 && n >= 3) {
        set_flag(v, v->off, f[2], 0);
    } else if (strcmp(ev, EV_GAME_END) == 0) {
        gv_init(v);
    }
}

#define OFF_NOTE " (mat ket noi)"

/* Noi cac ten co dead == want, cach nhau ", "; rong thi "-". Nguoi song dang mat ket
 * noi co ghi chu. */
static void join_names(const GameView *v, int want, char *out, size_t outsz)
{
    size_t pos = 0;
    snprintf(out, outsz, "-");
    for (int i = 0; i < v->n; i++) {
        if (v->dead[i] != want) continue;
        int w = snprintf(out + pos, outsz - pos, "%s%s%s", pos ? ", " : "", v->name[i],
                         v->off[i] && !v->dead[i] ? OFF_NOTE : "");
        if (w < 0 || (size_t)w >= outsz - pos) return;
        pos += (size_t)w;
    }
}

int gv_status(const GameView *v, long long now_ms, char *out, size_t outsz)
{
    if (v->phase[0] == '\0' && v->n == 0) {
        snprintf(out, outsz, "Khong trong van nao");
        return 0;
    }
    long long left = v->phase[0] != '\0' ? v->deadline_ms - now_ms : 0;
    if (left < 0) left = 0;
    char alive[MAX_PLAYERS * (USERNAME_MAX + 2 + sizeof OFF_NOTE) + 1];
    char gone[sizeof alive];
    join_names(v, 0, alive, sizeof alive);
    join_names(v, 1, gone, sizeof gone);
    int stand = v->focus[0] != '\0' && has_nominee(v);
    snprintf(out, outsz, "Pha %s (ngay %d), con %lld s. Vai: %s%s%s%s.%s%s%s Song: %s. Chet: %s",
             v->phase[0] ? v->phase : "-", v->day, (left + 999) / 1000,
             v->role[0] ? v->role : "?",
             v->mates[0] ? " (Soi: " : "", v->mates, v->mates[0] ? ")" : "",
             stand ? " Tren gian: " : "", stand ? v->focus : "", stand ? "." : "",
             alive, gone);
    return 1;
}

int gv_tick(GameView *v, long long now_ms, char *out, size_t outsz)
{
    if (v->phase[0] == '\0') return 0;
    long long left = v->deadline_ms - now_ms;
    int mark = 0;                    /* moc nho nhat vua qua */
    for (int i = 0; i < N_MARKS; i++) {
        if ((v->reminded & (1u << i)) || left > MARKS_S[i] * 1000LL) continue;
        v->reminded |= 1u << i;
        mark = MARKS_S[i];
    }
    if (mark == 0 || left <= 0) return 0;
    snprintf(out, outsz, "Con %d giay (pha %s)", mark, v->phase);
    return 1;
}

int gv_poll_timeout(const GameView *v, long long now_ms)
{
    if (v->phase[0] == '\0' || now_ms >= v->deadline_ms) return -1;
    for (int i = 0; i < N_MARKS; i++) {      /* moc lon nhat con lai = som nhat */
        if (v->reminded & (1u << i)) continue;
        long long ms = v->deadline_ms - MARKS_S[i] * 1000LL - now_ms;
        return ms > 0 ? (int)ms : 0;
    }
    return -1;
}
