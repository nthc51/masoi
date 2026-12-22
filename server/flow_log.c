/* Dinh dang cac dong log van. Nguyen nhan chet o day la nguyen nhan that
 * (khac EVT|DEATH); file chi duoc gui sau khi van ket thuc. */
#include "flow_log.h"

#include <stdio.h>
#include <time.h>

static const char *pname(const Game *g, int i) { return i >= 0 ? g->p[i].name : "-"; }

static void now_text(char *out, size_t cap)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (strftime(out, cap, "%Y-%m-%d %H:%M:%S", &tm) == 0) out[0] = '\0';
}

void flow_log_start(GameLog *gl, const Game *g, int room_id, const int roles_on[ROLE__COUNT],
                    const char *const peers[])
{
    char when[32], set[256];
    size_t m = 0;
    now_text(when, sizeof when);
    gamelog_raw(gl, "=== VAN %d | phong %d | bat dau %s ===", gl->id, room_id, when);
    set[0] = '\0';
    for (int r = 0; r < ROLE__COUNT && m < sizeof set; r++)
        m += (size_t)snprintf(set + m, sizeof set - m, " %s=%s", game_role_name(r),
                              roles_on[r] ? "ON" : "OFF");
    gamelog_raw(gl, "BO VAI:%s", set);
    gamelog_raw(gl, "NGUOI CHOI (%d):", g->n);
    for (int i = 0; i < g->n; i++)
        gamelog_raw(gl, "  %s %s %s", pname(g, i), peers[i] ? peers[i] : "-",
                    game_role_name(g->p[i].role));
}

static const char *cause_text(DeathCause c)
{
    switch (c) {
    case DC_BITTEN:   return "BITTEN";
    case DC_POISONED: return "POISONED";
    case DC_HANGED:   return CAUSE_HANGED;
    case DC_SHOT:     return CAUSE_SHOT;
    default:          return CAUSE_QUIT;
    }
}

static void log_deaths(GameLog *gl, const Game *g, const GameReport *rep)
{
    for (int k = 0; k < rep->ndeaths; k++) {
        int i = rep->deaths[k].idx;
        gamelog_line(gl, "CHET: %s (%s) %s", pname(g, i), game_role_name(g->p[i].role),
                     cause_text(rep->deaths[k].cause));
    }
}

/* So phan nguoi bi can khi dem ket thuc. Da chet (bi can, bi doc, roi van)
 * thi khong ghi o day. */
static void log_bite_outcome(GameLog *gl, const Game *g, const GameReport *rep)
{
    if (g->bite < 0 || !g->p[g->bite].alive) return;
    if (rep->elder_hit) gamelog_line(gl, "Gia lang %s mat 1 mang", pname(g, g->bite));
    else gamelog_line(gl, "%s song (duoc bao ve hoac duoc cuu)", pname(g, g->bite));
}

/* Phieu cho nguoi da chet/roi van truoc khi kiem: khong duoc dem -> "(huy)". */
static void log_nominate(GameLog *gl, const Game *g, const GameReport *rep)
{
    char list[1024];
    size_t m = 0;
    list[0] = '\0';
    for (int i = 0; i < g->n && m < sizeof list; i++) {
        int t = rep->votes[i];
        if (t == -2) continue;                       /* khong bau */
        m += (size_t)snprintf(list + m, sizeof list - m, "%s%s:%s%s", m ? "," : "",
                              pname(g, i), pname(g, t), t >= 0 && !g->p[t].alive ? "(huy)" : "");
    }
    gamelog_line(gl, "KET QUA DE CU: %s | %s", pname(g, rep->nominee), list);
}

static void log_final(GameLog *gl, const Game *g, const GameReport *rep, int nominee)
{
    char list[1024];
    size_t m = 0;
    list[0] = '\0';
    for (int i = 0; i < g->n && m < sizeof list; i++) {
        int fv = rep->votes[i];
        if (fv != FV_HANG && fv != FV_SPARE) continue;
        m += (size_t)snprintf(list + m, sizeof list - m, "%s%s:%s", m ? "," : "",
                              pname(g, i), fv == FV_HANG ? FINAL_HANG : FINAL_SPARE);
    }
    /* roi van giua FINAL_VOTE: khong treo duoc nua */
    int gone = rep->hanged < 0 && nominee >= 0 && !g->p[nominee].alive;
    gamelog_line(gl, "KET QUA TREO: %s | TREO %d THA %d | %s | %s%s", pname(g, nominee),
                 rep->hang, rep->spare, rep->hanged >= 0 ? VERDICT_HANGED : VERDICT_SPARED, list,
                 gone ? " | da roi van" : "");
}

static void log_phase(GameLog *gl, const Game *g)
{
    switch (g->phase) {
    case PHASE_ENDED:
        break;                                       /* da co dong KET THUC */
    case PHASE_HUNTER:
        gamelog_line(gl, "--- THO SAN: %s ---", pname(g, game_pending_hunter(g)));
        break;
    case PHASE_NIGHT:
    case PHASE_WITCH:
        gamelog_line(gl, "--- DEM %d: %s ---", g->day, proto_phase_name(g->phase));
        break;
    default:
        gamelog_line(gl, "--- NGAY %d: %s ---", g->day, proto_phase_name(g->phase));
    }
}

void flow_log_step(GameLog *gl, const Game *g, const GameReport *rep, int nominee)
{
    if (rep->from == PHASE_NIGHT) gamelog_line(gl, "KET QUA CAN: %s", pname(g, g->bite));
    if (rep->to == PHASE_DAY_ANNOUNCE) log_bite_outcome(gl, g, rep);
    if (rep->from == PHASE_NOMINATE) log_nominate(gl, g, rep);
    if (rep->from == PHASE_FINAL_VOTE) log_final(gl, g, rep, nominee);
    log_deaths(gl, g, rep);
    log_phase(gl, g);
}

void flow_log_quit(GameLog *gl, const Game *g, int idx, const GameReport *rep)
{
    gamelog_line(gl, "%s roi van", pname(g, idx));
    log_deaths(gl, g, rep);
}

void flow_log_end(GameLog *gl, const Game *g, const char *winner, const int won[],
                  const int olds[], const int news[])
{
    char when[32];
    now_text(when, sizeof when);
    gamelog_raw(gl, "=== KET THUC %s | THANG: %s ===", when, winner);
    for (int i = 0; i < g->n; i++) {
        int d = news[i] - olds[i];
        gamelog_raw(gl, "  %s %s %s %s%d -> %d", pname(g, i), game_role_name(g->p[i].role),
                    won[i] ? RESULT_WIN : RESULT_LOSE, d > 0 ? "+" : "", d, news[i]);
    }
}
