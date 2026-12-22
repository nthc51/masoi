/* Log tung van: cap ma, ghi file, doc lai de gui, chi muc lich su. */
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

#include "../common/config.h"
#include "../common/protocol.h"
#include "gamelog.h"

#define GAME_ID_MAX  1000000000     /* ten file co ma lon hon: bo qua */
#define ENTRY_MAX    96             /* 1 muc HISTORY */
#define LOG_LINE_MAX 2048

static int g_next = 1;              /* ma se cap cho van ke tiep */

static int ensure_dir(const char *path)
{
    struct stat st;
    if (mkdir(path, 0755) == 0) return 0;
    if (errno != EEXIST || stat(path, &st) != 0) return -1;
    return S_ISDIR(st.st_mode) ? 0 : -1;
}

/* Ma trong ten "game_<so>.log"; 0 neu khong dung mau. */
static int id_of_name(const char *name)
{
    if (strncmp(name, "game_", 5) != 0) return 0;
    const char *p = name + 5;
    if (*p < '0' || *p > '9') return 0;
    char *end;
    errno = 0;
    long v = strtol(p, &end, 10);
    if (errno != 0 || v <= 0 || v > GAME_ID_MAX || strcmp(end, ".log") != 0) return 0;
    return (int)v;
}

int gamelog_init(void)
{
    g_next = 1;
    if (ensure_dir(LOG_DIR) != 0 || ensure_dir(GAMES_DIR) != 0) return -1;
    DIR *d = opendir(GAMES_DIR);
    if (!d) return -1;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        int id = id_of_name(e->d_name);
        if (id >= g_next) g_next = id + 1;
    }
    closedir(d);
    return 0;
}

void gamelog_name(int id, char *out, size_t cap)
{
    snprintf(out, cap, "game_%d.log", id);
}

static void game_path(int id, char *out, size_t cap)
{
    char name[32];
    gamelog_name(id, name, sizeof name);
    snprintf(out, cap, "%s/%s", GAMES_DIR, name);
}

int gamelog_open(GameLog *gl)
{
    memset(gl, 0, sizeof *gl);
    for (;;) {
        gl->id = g_next;
        if (g_next < INT_MAX) g_next++;
        char path[128];
        game_path(gl->id, path, sizeof path);
        gl->fp = fopen(path, "wx");             /* khong bao gio ghi de */
        if (gl->fp) return 0;
        if (errno != EEXIST || gl->id == INT_MAX) return -1;
    }
}

static void write_line(GameLog *gl, int stamp, const char *fmt, va_list ap)
{
    if (!gl->fp) return;
    char text[LOG_LINE_MAX];
    vsnprintf(text, sizeof text, fmt, ap);
    for (char *p = text; *p; p++)
        if ((unsigned char)*p < 0x20 || *p == 0x7f) *p = '?';

    char ts[16] = "";
    if (stamp) {
        time_t now = time(NULL);
        struct tm tm;
        localtime_r(&now, &tm);
        if (strftime(ts, sizeof ts, "[%H:%M:%S] ", &tm) == 0) ts[0] = '\0';
    }
    int n = fprintf(gl->fp, "%s%s\n", ts, text);
    if (n > 0) gl->bytes += (size_t)n;
    fflush(gl->fp);             /* server chet giua van van con log */
}

void gamelog_raw(GameLog *gl, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    write_line(gl, 0, fmt, ap);
    va_end(ap);
}

void gamelog_line(GameLog *gl, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    write_line(gl, 1, fmt, ap);
    va_end(ap);
}

void gamelog_vote(GameLog *gl, const char *fmt, ...)
{
    if (!gl->fp) return;
    if (gl->bytes >= GAMELOG_VOTE_MAX) {
        if (!gl->votes_cut)
            gamelog_line(gl, "(log qua dai: luoc bo cac phieu can tiep theo)");
        gl->votes_cut = 1;
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    write_line(gl, 1, fmt, ap);
    va_end(ap);
}

int gamelog_close(GameLog *gl)
{
    if (!gl->fp) return 0;
    int bad = ferror(gl->fp) != 0;
    if (fclose(gl->fp) != 0) bad = 1;
    gl->fp = NULL;
    return bad ? -1 : 0;
}

int gamelog_load(int id, char **data, size_t *len)
{
    *data = NULL;
    *len = 0;
    char path[128];
    game_path(id, path, sizeof path);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    long size = -1;
    if (fseek(f, 0, SEEK_END) == 0) size = ftell(f);
    char *buf = NULL;
    if (size >= 0 && fseek(f, 0, SEEK_SET) == 0) buf = malloc((size_t)size + 1);
    if (buf && fread(buf, 1, (size_t)size, f) != (size_t)size) {
        free(buf);
        buf = NULL;
    }
    fclose(f);
    if (!buf) return -1;
    *data = buf;
    *len = (size_t)size;
    return 0;
}

/* ---- chi muc lich su ---- */
/* Dong truoc bi cut (khong co '\n') thi xuong dong de khong dinh vao dong moi. */
static int end_last_line(FILE *f)
{
    if (fseek(f, 0, SEEK_END) != 0) return -1;
    long size = ftell(f);
    if (size <= 0) return size < 0 ? -1 : 0;
    if (fseek(f, -1, SEEK_END) != 0) return -1;
    int last = fgetc(f);
    if (fseek(f, 0, SEEK_END) != 0) return -1;
    return (last != '\n' && fputc('\n', f) == EOF) ? -1 : 0;
}

int gamelog_index_add(int id, const char *winner, const GameHistRow rows[], int n)
{
    if (n < 0 || n > MAX_PLAYERS) return -1;
    char line[LOG_LINE_MAX];
    size_t len = 0;
    int w = snprintf(line, sizeof line, "%d|%lld|%s|", id, (long long)time(NULL), winner);
    for (int i = 0; w >= 0 && (size_t)w < sizeof line - len; i++) {
        len += (size_t)w;
        if (i == n) break;
        w = snprintf(line + len, sizeof line - len, "%s%s:%s:%s:%s%d", i ? "," : "",
                     rows[i].name, rows[i].role, rows[i].won ? RESULT_WIN : RESULT_LOSE,
                     rows[i].delta > 0 ? "+" : "", rows[i].delta);
    }
    if (w < 0 || (size_t)w >= sizeof line - len) return -1;

    FILE *f = fopen(GAMES_INDEX, "a+");
    if (!f) return -1;
    int bad = end_last_line(f) != 0 || fprintf(f, "%s\n", line) < 0;
    if (fclose(f) != 0) bad = 1;
    return bad ? -1 : 0;
}

/* 1..max ky tu, tat ca thuoc set. */
static int made_of(const char *s, const char *set, size_t max)
{
    size_t n = strlen(s);
    return n > 0 && n <= max && strspn(s, set) == n;
}

#define DIGITS "0123456789"

/* Tach tai cho theo sep thanh dung n truong; 0 neu thua/thieu. */
static int split_exact(char *s, char sep, char **f, int n)
{
    for (int i = 0; i < n; i++) {
        f[i] = s;
        char *p = strchr(s, sep);
        if ((p != NULL) != (i < n - 1)) return 0;
        if (p) { *p = '\0'; s = p + 1; }
    }
    return 1;
}

/* Muc cua user trong 1 dong index (sua tai cho); 0 neu khong co hoac dong hong. */
static int entry_of(char *line, const char *user, char *out, size_t cap)
{
    char *f[4];
    if (!split_exact(line, '|', f, 4)) return 0;
    if (!made_of(f[0], DIGITS, 10) || !made_of(f[1], DIGITS, 19)) return 0;
    if (strcmp(f[2], WINNER_VILLAGE) && strcmp(f[2], WINNER_WOLVES) &&
        strcmp(f[2], WINNER_IDIOT)) return 0;
    for (char *row = f[3], *next; row; row = next) {
        next = strchr(row, ',');
        if (next) *next++ = '\0';
        char *r[4];
        if (!split_exact(row, ':', r, 4) || strcasecmp(r[0], user) != 0) continue;
        if (!made_of(r[1], "ABCDEFGHIJKLMNOPQRSTUVWXYZ_", 16)) return 0;
        if (strcmp(r[2], RESULT_WIN) && strcmp(r[2], RESULT_LOSE)) return 0;
        if (strcmp(r[3], "+0") == 0) r[3]++;             /* dong cu */
        if (strcmp(r[3], "0") != 0 &&
            ((r[3][0] != '+' && r[3][0] != '-') || !made_of(r[3] + 1, DIGITS, 6))) return 0;
        int w = snprintf(out, cap, "%s:%s:%s:%s:%s:%s", f[0], f[1], f[2], r[1], r[2], r[3]);
        return w > 0 && (size_t)w < cap;
    }
    return 0;
}

/* HISTORY_TAIL byte cuoi cua index, bo dong bi cat o dau; *len = do dai.
 * Tra bo nho cap phat (nguoi goi free) hoac NULL; *start = dong nguyen dau tien. */
static char *read_tail(char **start, size_t *len)
{
    FILE *f = fopen(GAMES_INDEX, "rb");
    if (!f) return NULL;
    long size = -1, from = 0;
    if (fseek(f, 0, SEEK_END) == 0) size = ftell(f);
    /* doc them 1 byte phia truoc: neu la '\n' thi dong dau con nguyen */
    if (size > HISTORY_TAIL) from = size - HISTORY_TAIL - 1;
    char *buf = NULL;
    if (size > 0 && fseek(f, from, SEEK_SET) == 0) buf = malloc((size_t)(size - from));
    size_t got = buf ? fread(buf, 1, (size_t)(size - from), f) : 0;
    fclose(f);
    if (!buf) return NULL;
    *start = buf;
    if (from > 0) {
        char *nl = memchr(buf, '\n', got);
        *start = nl ? nl + 1 : buf + got;
    }
    *len = got - (size_t)(*start - buf);
    return buf;
}

int gamelog_history(const char *user, char *out, size_t cap)
{
    if (cap == 0) return 0;
    out[0] = '\0';
    char *s = NULL;
    size_t end = 0, used = 0;
    char *buf = read_tail(&s, &end);
    if (!buf) return 0;
    int count = 0;
    while (end > 0 && s[end - 1] != '\n') end--;        /* dong cuoi bi cut */
    while (end > 0 && count < HISTORY_SIZE) {
        s[--end] = '\0';
        size_t b = end;
        while (b > 0 && s[b - 1] != '\n') b--;
        char entry[ENTRY_MAX];
        if (entry_of(s + b, user, entry, sizeof entry)) {
            int w = snprintf(out + used, cap - used, "%s%s", count ? "," : "", entry);
            if (w < 0 || (size_t)w >= cap - used) {     /* het cho: bo muc nay */
                out[used] = '\0';
                break;
            }
            used += (size_t)w;
            count++;
        }
        end = b;
    }
    free(buf);
    return count;
}
