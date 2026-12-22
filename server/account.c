/* Kho tai khoan thuan: bang trong bo nho + file accounts.txt (dac ta muc 3). */
#include "account.h"

#include <crypt.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "../common/util.h"

#define LINE_MAX_BYTES 512
#define SALT_LEN       16
#define NFIELDS        7

static Account  *g_acc;
static int       g_n, g_cap;
static char      g_path[256];
static long long g_lock_ms;
static struct crypt_data g_cd;      /* ~31 KB: static, khong dat tren stack */
static int       g_locked;          /* file doc loi: cam ghi de */

/* ---- kiem tra du lieu ---- */
int acc_valid_username(const char *u)
{
    size_t n = strlen(u), i;
    if (n < USERNAME_MIN || n > USERNAME_MAX) return 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)u[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
              (c >= 'a' && c <= 'z') || c == '_')) return 0;
    }
    return 1;
}

int acc_valid_password(const char *p)
{
    size_t n = strlen(p), i;
    if (n < PASSWORD_MIN || n > PASSWORD_MAX) return 0;
    for (i = 0; i < n; i++)
        if (p[i] == '|' || p[i] == ' ') return 0;
    return 1;
}

/* ---- bang ---- */
int acc_find(const char *u)
{
    int i;
    for (i = 0; i < g_n; i++)
        if (strcasecmp(g_acc[i].name, u) == 0) return i;
    return -1;
}

const Account *acc_get(int idx)
{
    return (idx >= 0 && idx < g_n) ? &g_acc[idx] : NULL;
}

int acc_count(void) { return g_n; }

static int push(const Account *a)
{
    if (g_n == g_cap) {
        int ncap = g_cap ? g_cap * 2 : 16;
        Account *p = realloc(g_acc, (size_t)ncap * sizeof *p);
        if (!p) return -1;
        g_acc = p;
        g_cap = ncap;
    }
    g_acc[g_n++] = *a;
    return 0;
}

void acc_free(void)
{
    free(g_acc);
    g_acc = NULL;
    g_n = g_cap = 0;
}

/* ---- luu file: ghi .tmp, fsync, rename ---- */
static int save(void)
{
    char tmp[sizeof g_path + 8];
    FILE *f;
    int i, ok = 1, fd;
    snprintf(tmp, sizeof tmp, "%s.tmp", g_path);
    fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);   /* hash khong doc duoc boi nguoi khac */
    if (fd < 0) return -1;
    f = fdopen(fd, "w");
    if (!f) { close(fd); unlink(tmp); return -1; }
    for (i = 0; i < g_n; i++) {
        const Account *a = &g_acc[i];
        if (fprintf(f, "%s:%s:%d:%d:%d:%d:%lld\n", a->name, a->hash, a->score,
                    a->wins, a->losses, a->games, a->created) < 0) ok = 0;
    }
    if (fflush(f) != 0) ok = 0;
    if (ok && fsync(fileno(f)) != 0) ok = 0;
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, g_path) != 0) ok = 0;
    if (!ok) { unlink(tmp); return -1; }
    return 0;
}

/* ---- nap file ---- */
static int parse_int(const char *s, long long *out)
{
    char *end;
    long long v;
    if (!*s) return 0;
    errno = 0;
    v = strtoll(s, &end, 10);
    if (*end || errno || v < 0) return 0;
    *out = v;
    return 1;
}

static int parse_line(char *line, Account *a)
{
    char *f[NFIELDS + 1];
    int nf = 0, i;
    long long v[5];
    char *p = line;
    f[nf++] = p;
    while ((p = strchr(p, ':')) != NULL) {
        *p++ = 0;
        if (nf > NFIELDS) return 0;
        f[nf++] = p;
    }
    if (nf != NFIELDS) return 0;
    if (!acc_valid_username(f[0])) return 0;
    if (strncmp(f[1], "$6$", 3) != 0 || strlen(f[1]) <= 3 || strlen(f[1]) >= sizeof a->hash)
        return 0;
    for (i = 0; i < 5; i++)
        if (!parse_int(f[2 + i], &v[i])) return 0;
    for (i = 0; i < 4; i++)
        if (v[i] > 2147483647LL) return 0;
    memset(a, 0, sizeof *a);
    /* do dai da kiem tra o tren nen memcpy an toan (a da memset 0) */
    memcpy(a->name, f[0], strlen(f[0]));
    memcpy(a->hash, f[1], strlen(f[1]));
    a->score = (int)v[0]; a->wins = (int)v[1];
    a->losses = (int)v[2]; a->games = (int)v[3];
    a->created = v[4];
    return 1;
}

/* Xu ly 1 dong da gom; tra 1 neu nhan, 0 neu bo (hong/trung), -1 het bo nho. */
static int load_line(char *line, size_t len, int too_long)
{
    Account a;
    if (len > 0 && line[len - 1] == '\r') line[--len] = 0;   /* file CRLF */
    if (too_long || !parse_line(line, &a)) return 0;
    if (acc_find(a.name) >= 0) return 0;
    return push(&a) == 0 ? 1 : -1;
}

/* Loi doc / het bo nho khi nap: khoa ghi, bo bang, de main.c tu choi chay. */
static int load_fail(FILE *f)
{
    fclose(f);
    acc_free();
    g_locked = 1;
    return -1;
}

int acc_init(const char *path, long long lock_ms, int *bad)
{
    char line[LINE_MAX_BYTES + 2];
    size_t len = 0;
    int c, too_long = 0, nbad = 0;
    FILE *f;

    acc_free();
    snprintf(g_path, sizeof g_path, "%s", path);
    g_lock_ms = lock_ms;
    if (bad) *bad = 0;
    g_locked = 0;
    f = fopen(g_path, "r");
    if (!f) {
        if (errno == ENOENT) return 0;
        g_locked = 1;                   /* khong doc duoc: cam ghi de file */
        return -1;
    }
    for (;;) {
        c = getc(f);
        if (c == EOF && len == 0 && !too_long) break;
        if (c == '\n' || c == EOF) {
            line[len] = 0;
            int r = load_line(line, len, too_long);
            if (r < 0) return load_fail(f);
            if (r == 0) nbad++;
            len = 0;
            too_long = 0;
            if (c == EOF) break;
        } else if (len >= LINE_MAX_BYTES) {
            too_long = 1;               /* doc bo toi '\n' */
        } else {
            line[len++] = (char)c;
        }
    }
    if (ferror(f)) return load_fail(f);   /* loi doc giua file khong phai EOF */
    fclose(f);
    if (bad) *bad = nbad;
    return g_n;
}

/* ---- bam mat khau ---- */
static const char SALT_CHARS[] =
    "./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";

static int make_setting(char *out, size_t cap)
{
    unsigned char r[SALT_LEN];
    char salt[SALT_LEN + 1];
    int i;
    if (util_random_bytes(r, sizeof r) != 0) return -1;
    for (i = 0; i < SALT_LEN; i++) salt[i] = SALT_CHARS[r[i] & 63];
    salt[SALT_LEN] = 0;
    snprintf(out, cap, "$6$%s$", salt);
    return 0;
}

/* Bam p voi setting (salt moi hoac hash cu); chep ket qua vao out. */
static int hash_with(const char *p, const char *setting, char *out, size_t cap)
{
    char *h;
    g_cd.initialized = 0;
    h = crypt_r(p, setting, &g_cd);
    if (!h || h[0] == '*' || strlen(h) >= cap) return -1;
    snprintf(out, cap, "%s", h);
    return 0;
}

static int check_password(const Account *a, const char *p)
{
    char out[sizeof a->hash];
    if (hash_with(p, a->hash, out, sizeof out) != 0) return 0;
    return strcmp(out, a->hash) == 0;
}

static int new_hash(const char *p, char *out, size_t cap)
{
    char setting[32];
    if (make_setting(setting, sizeof setting) != 0) return -1;
    return hash_with(p, setting, out, cap);
}

/* ---- thao tac ---- */
AccResult acc_register(const char *u, const char *p, long long now_unix)
{
    Account a;
    if (g_locked) return ACC_IO;
    if (!acc_valid_username(u)) return ACC_BAD_USERNAME;
    if (!acc_valid_password(p)) return ACC_BAD_PASSWORD;
    if (acc_find(u) >= 0) return ACC_EXISTS;
    memset(&a, 0, sizeof a);
    snprintf(a.name, sizeof a.name, "%s", u);
    a.created = now_unix;
    if (new_hash(p, a.hash, sizeof a.hash) != 0) return ACC_IO;
    if (push(&a) != 0) return ACC_IO;
    if (save() != 0) { g_n--; return ACC_IO; }   /* hoan tac */
    return ACC_OK;
}

AccResult acc_login(const char *u, const char *p, long long now_ms, int *idx, long long *wait_ms)
{
    int i = acc_find(u);
    Account *a;
    if (i < 0) return ACC_FAILED;
    a = &g_acc[i];
    if (a->lock_until_ms > now_ms) {
        if (wait_ms) *wait_ms = a->lock_until_ms - now_ms;
        return ACC_LOCKED;
    }
    if (!check_password(a, p)) {
        if (++a->fails >= LOGIN_MAX_FAILS) {
            a->lock_until_ms = now_ms + g_lock_ms;
            a->fails = 0;
        }
        return ACC_FAILED;
    }
    a->fails = 0;
    a->lock_until_ms = 0;
    if (idx) *idx = i;
    return ACC_OK;
}

AccResult acc_chpass(int idx, const char *old_p, const char *new_p)
{
    char old_hash[sizeof g_acc->hash], nh[sizeof g_acc->hash];
    Account *a;
    if (g_locked) return ACC_IO;
    if (idx < 0 || idx >= g_n) return ACC_FAILED;
    a = &g_acc[idx];
    if (!check_password(a, old_p)) return ACC_WRONG_OLD;
    if (!acc_valid_password(new_p)) return ACC_BAD_PASSWORD;
    if (new_hash(new_p, nh, sizeof nh) != 0) return ACC_IO;
    memcpy(old_hash, a->hash, sizeof old_hash);
    memcpy(a->hash, nh, sizeof nh);
    if (save() != 0) {                           /* hoan tac */
        memcpy(a->hash, old_hash, sizeof old_hash);
        return ACC_IO;
    }
    return ACC_OK;
}

AccResult acc_record_results(const char *const names[], const int won[],
                             const int new_score[], int n)
{
    int i;
    for (i = 0; i < n; i++) {
        int idx = acc_find(names[i]);
        if (idx < 0) continue;
        Account *a = &g_acc[idx];
        a->score = new_score[i];
        if (won[i]) a->wins++;
        else a->losses++;
        a->games++;
    }
    if (g_locked || save() != 0) return ACC_IO;
    return ACC_OK;
}

/* ---- xep hang ---- */
static int cmp_rank(const void *x, const void *y)
{
    const Account *a = &g_acc[*(const int *)x], *b = &g_acc[*(const int *)y];
    if (a->score != b->score) return b->score - a->score;
    if (a->wins != b->wins) return b->wins - a->wins;
    return strcasecmp(a->name, b->name);
}

int acc_top(int *out, int max)
{
    int *idx, i, n;
    if (g_n == 0 || max <= 0) return 0;
    idx = malloc((size_t)g_n * sizeof *idx);
    if (!idx) return 0;
    for (i = 0; i < g_n; i++) idx[i] = i;
    qsort(idx, (size_t)g_n, sizeof *idx, cmp_rank);
    n = g_n < max ? g_n : max;
    for (i = 0; i < n; i++) out[i] = idx[i];
    free(idx);
    return n;
}
