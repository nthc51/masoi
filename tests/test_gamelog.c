/* Test server/gamelog.c: ma van, ghi/doc log, tran phieu, chi muc lich su.
 * Moi test chay trong thu muc tam rieng (mkdtemp + chdir). */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../common/config.h"
#include "../server/gamelog.h"

static int g_checks, g_fails;

#define CHECK(cond) do { \
        g_checks++; \
        if (!(cond)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

static char g_tmp[64];

static void rm_tree(const char *path)
{
    DIR *d = opendir(path);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) != NULL) {
            if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
            char sub[512];
            snprintf(sub, sizeof sub, "%s/%s", path, e->d_name);
            rm_tree(sub);
        }
        closedir(d);
    }
    (void)remove(path);
}

static void enter_tmp(void)
{
    snprintf(g_tmp, sizeof g_tmp, "/tmp/ww_gamelog_XXXXXX");
    if (!mkdtemp(g_tmp) || chdir(g_tmp) != 0) { perror("mkdtemp"); exit(2); }
}

static void leave_tmp(void)
{
    if (chdir("/") != 0) { perror("chdir"); exit(2); }
    rm_tree(g_tmp);
}

static void put_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fputs(text, f);
    fclose(f);
}

static void append_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "ab");
    if (!f) { perror(path); exit(2); }
    fputs(text, f);
    fclose(f);
}

/* Doc ca file vao bo nho, them '\0'. */
static char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    static char buf[256 * 1024];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = '\0';
    if (len) *len = n;
    return buf;
}

static int count_of(const char *s, const char *needle)
{
    int n = 0;
    for (s = strstr(s, needle); s; s = strstr(s + 1, needle)) n++;
    return n;
}

static int open_id(void)
{
    GameLog gl;
    CHECK(gamelog_open(&gl) == 0);
    CHECK(gl.fp != NULL);
    CHECK(gamelog_close(&gl) == 0);
    return gl.id;
}

static void test_ids(void)
{
    enter_tmp();
    CHECK(gamelog_init() == 0);
    CHECK(open_id() == 1);
    CHECK(open_id() == 2);

    put_file(GAMES_DIR "/game_9.log", "cu\n");
    put_file(GAMES_DIR "/game_x.log", "");
    put_file(GAMES_DIR "/game_12.log.bak", "");
    put_file(GAMES_DIR "/game_-3.log", "");
    CHECK(gamelog_init() == 0);
    CHECK(open_id() == 10);

    put_file(GAMES_DIR "/game_11.log", "giu nguyen\n");
    CHECK(open_id() == 12);
    const char *s = slurp(GAMES_DIR "/game_11.log", NULL);
    CHECK(s && strcmp(s, "giu nguyen\n") == 0);

    char name[32];
    gamelog_name(7, name, sizeof name);
    CHECK(strcmp(name, "game_7.log") == 0);
    leave_tmp();
}

static int is_stamped(const char *s)
{
    const char *pat = "[dd:dd:dd] ";
    for (int i = 0; pat[i]; i++) {
        if (pat[i] == 'd') {
            if (s[i] < '0' || s[i] > '9') return 0;
        } else if (s[i] != pat[i]) {
            return 0;
        }
    }
    return 1;
}

static void test_write_load(void)
{
    enter_tmp();
    CHECK(gamelog_init() == 0);
    GameLog gl;
    CHECK(gamelog_open(&gl) == 0);
    gamelog_raw(&gl, "=== VAN %d ===", gl.id);
    gamelog_line(&gl, "%s chon can %s", "ann", "bob");

    /* ghi xong la co tren dia (fflush tung dong) */
    size_t flen = 0;
    const char *s = slurp(GAMES_DIR "/game_1.log", &flen);
    CHECK(s && flen == gl.bytes && flen > 0);
    CHECK(gamelog_close(&gl) == 0);
    CHECK(gl.fp == NULL);
    CHECK(gamelog_close(&gl) == 0);

    char *data = NULL;
    size_t len = 0;
    CHECK(gamelog_load(gl.id, &data, &len) == 0);
    s = slurp(GAMES_DIR "/game_1.log", &flen);
    CHECK(data && len == flen && memcmp(data, s, len) == 0);
    CHECK(s && strncmp(s, "=== VAN 1 ===\n", 14) == 0);
    CHECK(s && flen > 14 && is_stamped(s + 14));
    CHECK(s && flen > 25 && strcmp(s + 25, "ann chon can bob\n") == 0);
    free(data);

    data = NULL;
    CHECK(gamelog_load(999, &data, &len) == -1);
    CHECK(data == NULL);
    leave_tmp();
}

static void test_vote_cap(void)
{
    enter_tmp();
    CHECK(gamelog_init() == 0);
    GameLog gl;
    CHECK(gamelog_open(&gl) == 0);
    for (int i = 0; i < 4000; i++)
        gamelog_vote(&gl, "ann (WOLF) chon can bob %d", i);
    CHECK(gl.bytes >= GAMELOG_VOTE_MAX);
    CHECK(gl.bytes < GAMELOG_VOTE_MAX + 256);
    CHECK(gl.votes_cut == 1);
    size_t before = gl.bytes;
    gamelog_vote(&gl, "them nua");
    CHECK(gl.bytes == before);
    gamelog_line(&gl, "CHET: bob");
    CHECK(gamelog_close(&gl) == 0);

    const char *s = slurp(GAMES_DIR "/game_1.log", NULL);
    CHECK(s && count_of(s, "] (log qua dai: luoc bo bot cac dong lap lai)\n") == 1);
    CHECK(s && count_of(s, "CHET: bob\n") == 1);
    CHECK(s && count_of(s, "them nua") == 0);
    CHECK(s && count_of(s, "chon can bob 3999\n") == 0);
    leave_tmp();
}

static void test_no_file(void)
{
    enter_tmp();
    CHECK(mkdir(LOG_DIR, 0755) == 0);
    put_file(GAMES_DIR, "file thuong");
    CHECK(gamelog_init() == -1);
    GameLog gl;
    CHECK(gamelog_open(&gl) == -1);
    CHECK(gl.fp == NULL);
    CHECK(gl.id > 0);
    gamelog_raw(&gl, "a");
    gamelog_line(&gl, "b");
    gamelog_vote(&gl, "c");
    CHECK(gl.bytes == 0);
    CHECK(gamelog_close(&gl) == 0);
    GameHistRow r = { "ann", "WOLF", 1, 3 };
    CHECK(gamelog_index_add(gl.id, "WOLVES", &r, 1) == -1);
    leave_tmp();
}

/* Van 'id': co bob; them ann neu with_ann. */
static void add_game(int id, int with_ann)
{
    GameHistRow rows[2] = {
        { "bob", "WOLF", 0, -1 },
        { "Ann", "SEER", 1, 3 },
    };
    CHECK(gamelog_index_add(id, "VILLAGE", rows, with_ann ? 2 : 1) == 0);
}

/* Muc dau cua out phai la "<id>:<so>:VILLAGE:SEER:WIN:+3". */
static int entry_is(const char *p, int id)
{
    int got = 0, used = 0;
    long long t = 0;
    if (sscanf(p, "%9d:%18lld%n", &got, &t, &used) != 2) return 0;
    if (got != id || t <= 0) return 0;
    const char *rest = ":VILLAGE:SEER:WIN:+3";
    size_t n = strlen(rest);
    return strncmp(p + used, rest, n) == 0 &&
           (p[used + n] == ',' || p[used + n] == '\0');
}

static void test_history(void)
{
    enter_tmp();
    CHECK(gamelog_init() == 0);
    char out[1024];
    CHECK(gamelog_history("ann", out, sizeof out) == 0);   /* chua co index */
    CHECK(out[0] == '\0');

    for (int id = 1; id <= 12; id++) add_game(id, id != 5);
    CHECK(gamelog_history("ANN", out, sizeof out) == HISTORY_SIZE);
    const int want[] = { 12, 11, 10, 9, 8, 7, 6, 4, 3, 2 };
    const char *p = out;
    for (int i = 0; i < HISTORY_SIZE && p; i++) {
        CHECK(entry_is(p, want[i]));
        p = strchr(p, ',');
        if (p) p++;
    }
    CHECK(count_of(out, ",") == HISTORY_SIZE - 1);

    CHECK(gamelog_history("nguoila", out, sizeof out) == 0 && out[0] == '\0');
    CHECK(gamelog_history("an", out, sizeof out) == 0 && out[0] == '\0');
    CHECK(gamelog_history("nn", out, sizeof out) == 0 && out[0] == '\0');

    /* cap nho: chi lay muc nguyen ven, khong tran */
    memset(out, 'z', sizeof out);
    int n = gamelog_history("ann", out, 80);
    CHECK(n >= 1 && n < HISTORY_SIZE);
    CHECK(strlen(out) < 80 && out[80] == 'z');
    CHECK(count_of(out, ",") == n - 1);
    CHECK(gamelog_history("ann", out, 5) == 0 && out[0] == '\0');
    memset(out, 'z', sizeof out);
    CHECK(gamelog_history("ann", out, 0) == 0 && out[0] == 'z');
    leave_tmp();
}

static void test_history_bad_lines(void)
{
    enter_tmp();
    CHECK(gamelog_init() == 0);
    add_game(1, 1);
    append_file(GAMES_INDEX,
                "rac\n\n|||\n"
                "x|1|VILLAGE|ann:SEER:WIN:+3\n"
                "3|1|AI|ann:SEER:WIN:+3\n"
                "4|1|VILLAGE|ann:SEER\n"
                "5|1|VILLAGE|ann:SEER:HOA:+3\n"
                "6|1|VILLAGE|ann:SEER:WIN:ba\n"
                "7|1|VILLAGE|ann:SE|ER:WIN:+3\n");
    add_game(8, 1);
    append_file(GAMES_INDEX, "9|1|VILLAGE|ann:SEER:WIN:+3");   /* dong cut */
    char out[1024];
    CHECK(gamelog_history("ann", out, sizeof out) == 2);
    CHECK(entry_is(out, 8));
    const char *p = strchr(out, ',');
    CHECK(p && entry_is(p + 1, 1));
    /* ghi tiep sau dong cut: dong moi khong bi dinh vao */
    add_game(10, 1);
    CHECK(gamelog_history("ann", out, sizeof out) >= 3);
    CHECK(entry_is(out, 10));
    leave_tmp();
}

/* Diem doi 0 ghi "0" (nhu GAME_RESULT); dong cu "+0" van doc duoc, tra ve "0". */
static void test_history_zero(void)
{
    enter_tmp();
    CHECK(gamelog_init() == 0);
    GameHistRow r = { "ann", "VILLAGER", 0, 0 };
    CHECK(gamelog_index_add(1, "WOLVES", &r, 1) == 0);
    char raw[256] = "";
    FILE *f = fopen(GAMES_INDEX, "rb");
    CHECK(f != NULL);
    if (f) {
        CHECK(fgets(raw, sizeof raw, f) != NULL);
        fclose(f);
    }
    CHECK(strstr(raw, "|ann:VILLAGER:LOSE:0\n") != NULL);
    append_file(GAMES_INDEX, "2|1|WOLVES|ann:VILLAGER:LOSE:+0\n");
    char out[256];
    CHECK(gamelog_history("ann", out, sizeof out) == 2);
    CHECK(strncmp(out, "2:1:WOLVES:VILLAGER:LOSE:0,1:", 29) == 0);
    size_t n = strlen(out);
    CHECK(n > 7 && strcmp(out + n - 7, ":LOSE:0") == 0);
    leave_tmp();
}

static void test_history_tail(void)
{
    enter_tmp();
    CHECK(gamelog_init() == 0);
    /* dong dau: chi co o ngoai HISTORY_TAIL byte cuoi */
    put_file(GAMES_INDEX, "1|1|VILLAGE|ann:SEER:WIN:+3\n");
    FILE *f = fopen(GAMES_INDEX, "ab");
    CHECK(f != NULL);
    if (!f) return;
    /* dong bi cat o bien: phan duoi van giong 1 dong hop le */
    const char *cut = "2|1|VILLAGE|ann:SEER:WIN:+3\n";
    const char *last = "3|1|VILLAGE|ann:SEER:WIN:+3\n";
    fputs("77", f);
    fputs(cut, f);
    size_t pad = HISTORY_TAIL - strlen(cut) - strlen(last);
    for (size_t i = 0; i < pad; i++) fputc(i % 64 == 63 || i == pad - 1 ? '\n' : 'x', f);
    fputs(last, f);
    fclose(f);
    char out[256];
    /* bien tail nam dung sau "77": "2|..." la phan cuoi cua dong "772|..." */
    CHECK(gamelog_history("ann", out, sizeof out) == 1);
    CHECK(entry_is(out, 3));

    /* them 1 van: van moi nhat van doc duoc */
    add_game(4, 1);
    CHECK(gamelog_history("ann", out, sizeof out) == 2);
    CHECK(entry_is(out, 4));
    leave_tmp();
}

int main(void)
{
    test_ids();
    test_write_load();
    test_vote_cap();
    test_no_file();
    test_history();
    test_history_bad_lines();
    test_history_zero();
    test_history_tail();
    printf("test_gamelog: %d/%d PASS\n", g_checks - g_fails, g_checks);
    return g_fails ? 1 : 0;
}
