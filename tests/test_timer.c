/* Unit test cho server/timer.c (khong can mang, khong dong ho that). */
#include <limits.h>
#include <stdio.h>

#include "../server/timer.h"

static int g_checks, g_fails;

#define CHECK(cond) do { \
        g_checks++; \
        if (!(cond)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

/* ---- callback ghi lai thu tu goi ---- */
#define MAXREC 2048
static int g_rec[MAXREC], g_nrec;
static long long g_rec_now;

static int V[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };

static void on_fire(void *arg, long long now)
{
    if (g_nrec < MAXREC) g_rec[g_nrec++] = *(int *)arg;
    g_rec_now = now;
}

static void begin(void)
{
    timer_free();
    g_nrec = 0;
    g_rec_now = -1;
}

static void test_order(void)
{
    begin();
    int a = timer_add(30, on_fire, &V[3]);
    int b = timer_add(10, on_fire, &V[1]);
    int c = timer_add(20, on_fire, &V[2]);
    CHECK(a > 0 && b > 0 && c > 0);
    CHECK(a != b && b != c && a != c);
    CHECK(timer_next() == 10);
    timer_run(25);
    CHECK(g_nrec == 2 && g_rec[0] == 1 && g_rec[1] == 2);
    CHECK(g_rec_now == 25);
    CHECK(timer_next() == 30);
    /* cung han: theo thu tu them */
    timer_add(30, on_fire, &V[4]);
    timer_add(30, on_fire, &V[5]);
    timer_run(30);
    CHECK(g_nrec == 5 && g_rec[2] == 3 && g_rec[3] == 4 && g_rec[4] == 5);
    CHECK(timer_next() == -1);
}

static void test_catch_up(void)
{
    begin();
    timer_add(500, on_fire, &V[3]);
    timer_add(1, on_fire, &V[1]);
    timer_add(1000, on_fire, &V[4]);
    timer_add(200, on_fire, &V[2]);
    timer_add(1001, on_fire, &V[5]);
    timer_run(1000);
    CHECK(g_nrec == 4);
    CHECK(g_rec[0] == 1 && g_rec[1] == 2 && g_rec[2] == 3 && g_rec[3] == 4);
    timer_run(1000);
    CHECK(g_nrec == 4);                 /* moi cai dung mot lan */
    CHECK(timer_next() == 1001);
}

static void test_cancel(void)
{
    begin();
    int a = timer_add(10, on_fire, &V[1]);
    timer_add(20, on_fire, &V[2]);
    timer_cancel(a);
    timer_cancel(a);                    /* da huy */
    timer_cancel(0);
    timer_cancel(-5);
    timer_cancel(123456);
    CHECK(timer_next() == 20);
    timer_run(100);
    CHECK(g_nrec == 1 && g_rec[0] == 2);
    timer_cancel(a);                    /* sau khi chay het */
    CHECK(timer_next() == -1);
}

static int g_victim;

static void on_add_due(void *arg, long long now)
{
    on_fire(arg, now);
    timer_add(now - 5, on_fire, &V[6]);  /* da qua han */
    timer_add(now, on_fire, &V[7]);      /* dung han */
}

static void on_cancel_other(void *arg, long long now)
{
    on_fire(arg, now);
    timer_cancel(g_victim);
}

static void test_reentrant(void)
{
    begin();
    timer_add(10, on_add_due, &V[1]);
    timer_add(20, on_fire, &V[2]);
    timer_run(50);
    CHECK(g_nrec == 2 && g_rec[0] == 1 && g_rec[1] == 2);
    CHECK(timer_next() == 45);
    CHECK(timer_poll_timeout(50) == 0);
    timer_run(50);                       /* luot sau moi chay */
    CHECK(g_nrec == 4 && g_rec[2] == 6 && g_rec[3] == 7);
    CHECK(timer_next() == -1);

    begin();
    timer_add(10, on_cancel_other, &V[1]);
    g_victim = timer_add(20, on_fire, &V[2]);
    timer_add(30, on_fire, &V[3]);
    timer_run(50);
    CHECK(g_nrec == 2 && g_rec[0] == 1 && g_rec[1] == 3);
    CHECK(timer_next() == -1);
}

static void test_poll_timeout(void)
{
    begin();
    CHECK(timer_poll_timeout(1000) == -1);
    int a = timer_add(900, on_fire, &V[1]);
    CHECK(timer_poll_timeout(1000) == 0);
    CHECK(timer_poll_timeout(900) == 0);
    timer_cancel(a);
    a = timer_add(2500, on_fire, &V[1]);
    CHECK(timer_poll_timeout(1000) == 1500);
    timer_cancel(a);
    timer_add((long long)INT_MAX * 10, on_fire, &V[1]);
    CHECK(timer_poll_timeout(0) == INT_MAX);
    CHECK(g_nrec == 0);
}

static void test_many(void)
{
    static int val[1000], id[1000];
    begin();
    for (int i = 0; i < 1000; i++) {
        val[i] = i;
        id[i] = timer_add(1000 - i, on_fire, &val[i]);
        CHECK(id[i] > 0);
        if (i % 2 == 1) timer_cancel(id[i - 1]);   /* huy xen ke: con lai i le */
    }
    CHECK(timer_next() == 1);
    timer_run(500);                                /* han 1..500 <=> i >= 500 */
    CHECK(g_nrec == 250);
    CHECK(g_rec[0] == 999 && g_rec[249] == 501);
    CHECK(timer_next() == 501);
    timer_free();                                  /* con 250 hen gio chua chay */
    CHECK(timer_next() == -1);
    timer_run(100000);
    CHECK(g_nrec == 250);
    CHECK(timer_add(5, on_fire, &val[0]) > 0);     /* dung lai duoc sau free */
}

int main(void)
{
    test_order();
    test_catch_up();
    test_cancel();
    test_reentrant();
    test_poll_timeout();
    test_many();
    timer_free();
    printf("test_timer: %d/%d PASS\n", g_checks - g_fails, g_checks);
    return g_fails ? 1 : 0;
}
