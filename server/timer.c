/* Hen gio: bang dong khong sap xep, tim han som nhat bang quet (so hen gio it). */
#include "timer.h"

#include <limits.h>
#include <stddef.h>
#include <stdlib.h>

typedef struct {
    long long          deadline;
    unsigned long long seq;    /* thu tu them: pha hoa va danh dau luot chay */
    int                id;
    timer_fn           fn;
    void              *arg;
} Timer;

static Timer *g_timers;
static size_t g_n, g_cap;
static unsigned long long g_seq;
static int g_last_id;

static int find_id(int id)
{
    for (size_t i = 0; i < g_n; i++)
        if (g_timers[i].id == id) return (int)i;
    return -1;
}

static void remove_at(size_t i)
{
    g_timers[i] = g_timers[--g_n];
}

int timer_add(long long deadline_ms, timer_fn fn, void *arg)
{
    if (g_n == g_cap) {
        size_t cap = g_cap ? g_cap * 2 : 16;
        Timer *p = realloc(g_timers, cap * sizeof *p);
        if (p == NULL) return 0;
        g_timers = p;
        g_cap = cap;
    }
    do {   /* quay vong id: bo qua id dang dung */
        g_last_id = g_last_id == INT_MAX ? 1 : g_last_id + 1;
    } while (find_id(g_last_id) >= 0);
    g_timers[g_n++] = (Timer){ deadline_ms, ++g_seq, g_last_id, fn, arg };
    return g_last_id;
}

void timer_cancel(int id)
{
    int i = find_id(id);
    if (i >= 0) remove_at((size_t)i);
}

/* Chi so hen gio som nhat co seq <= max_seq; -1 neu khong co. */
static int earliest(unsigned long long max_seq)
{
    int best = -1;
    for (size_t i = 0; i < g_n; i++) {
        const Timer *t = &g_timers[i];
        if (t->seq > max_seq) continue;
        if (best < 0 || t->deadline < g_timers[best].deadline ||
            (t->deadline == g_timers[best].deadline && t->seq < g_timers[best].seq))
            best = (int)i;
    }
    return best;
}

long long timer_next(void)
{
    int i = earliest(ULLONG_MAX);
    return i < 0 ? -1 : g_timers[i].deadline;
}

int timer_poll_timeout(long long now)
{
    int i = earliest(ULLONG_MAX);
    if (i < 0) return -1;
    long long left = g_timers[i].deadline - now;
    if (left <= 0) return 0;
    return left > INT_MAX ? INT_MAX : (int)left;
}

void timer_run(long long now)
{
    unsigned long long mark = g_seq;   /* hen gio them tu callback co seq > mark */
    for (;;) {
        /* quet lai moi vong: callback co the huy/them, doi vi tri trong bang */
        int i = earliest(mark);
        /* phan tu som nhat trong luot nay chua toi han -> het viec */
        if (i < 0 || g_timers[i].deadline > now) break;
        Timer t = g_timers[i];
        remove_at((size_t)i);          /* go truoc khi goi: moi cai 1 lan */
        t.fn(t.arg, now);
    }
}

void timer_free(void)
{
    free(g_timers);
    g_timers = NULL;
    g_n = g_cap = 0;
}
