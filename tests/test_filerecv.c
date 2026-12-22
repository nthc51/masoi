/* Unit test cho client/filerecv.c. Chay trong thu muc tam. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../client/filerecv.h"
#include "../common/config.h"
#include "../common/protocol.h"

static int g_checks, g_fails;

#define CHECK(cond) do { \
        g_checks++; \
        if (!(cond)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

/* Gia lap client: cac dong thuong gom vao lines, thong bao file vao msgs. */
typedef struct {
    LineBuf  lb;
    FileRecv fr;
    char     lines[1024];
    char     msgs[1024];
    int      broken;        /* client se ngat ket noi */
} Rx;

static void add(char *dst, size_t cap, const char *s)
{
    size_t n = strlen(dst);
    snprintf(dst + n, cap - n, "%s\n", s);
}

static int on_line(void *ctx, char *line, int too_long)
{
    Rx *x = ctx;
    char msg[256] = "";
    if (too_long) return 0;
    int rc = x->fr.active ? fr_end(&x->fr, line, msg, sizeof msg)
                          : fr_begin(&x->fr, line, msg, sizeof msg);
    if (rc == 0) {
        add(x->lines, sizeof x->lines, line);
        return 0;
    }
    if (msg[0] != '\0') add(x->msgs, sizeof x->msgs, msg);
    if (rc < 0) x->broken = 1;
    return 1;
}

static void rx_init(Rx *x)
{
    memset(x, 0, sizeof *x);
    lb_init(&x->lb);
    fr_init(&x->fr);
}

static void rx_feed(Rx *x, const char *d, size_t n)
{
    size_t off = 0;
    while (off < n && !x->broken) {
        if (fr_want(&x->fr) > 0) off += fr_feed(&x->fr, d + off, n - off);
        else off += lb_feed(&x->lb, d + off, n - off, on_line, x);
    }
}

/* dong A + FILE_BEGIN + body + FILE_END + dong B */
static size_t make_stream(char *out, size_t cap, const char *name,
                          const char *body, size_t len)
{
    int h = snprintf(out, cap, "dong A\nEVT|FILE_BEGIN|%s|%zu\n", name, len);
    memcpy(out + h, body, len);
    int t = snprintf(out + h + len, cap - h - len,
                     "EVT|FILE_END|%s\ndong B\n", name);
    return (size_t)h + len + (size_t)t;
}

static int file_is(const char *path, const char *body, size_t len)
{
    char got[512];
    FILE *f = fopen(path, "rb");
    if (f == NULL) return 0;
    size_t n = fread(got, 1, sizeof got, f);
    fclose(f);
    return n == len && memcmp(got, body, len) == 0;
}

/* So muc trong downloads/ (0 neu khong co thu muc). */
static int dl_count(void)
{
    DIR *d = opendir(DOWNLOAD_DIR);
    if (d == NULL) return 0;
    int n = 0;
    struct dirent *e;
    while ((e = readdir(d)) != NULL)
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0) n++;
    closedir(d);
    return n;
}

static void dl_clean(void)
{
    DIR *d = opendir(DOWNLOAD_DIR);
    if (d != NULL) {
        struct dirent *e;
        char p[512];
        while ((e = readdir(d)) != NULL) {
            snprintf(p, sizeof p, "%s/%s", DOWNLOAD_DIR, e->d_name);
            unlink(p);
        }
        closedir(d);
        rmdir(DOWNLOAD_DIR);
    }
    unlink(DOWNLOAD_DIR);
}

static const char BODY[] = "vai\0 ann\r\nEVT|FILE_END|x\n\nEVT|FILE_END|g.log\nhet";
#define BODY_LEN (sizeof BODY - 1)

static void check_saved(Rx *x)
{
    CHECK(!x->broken);
    CHECK(strcmp(x->lines, "dong A\ndong B\n") == 0);
    CHECK(file_is(DOWNLOAD_DIR "/g.log", BODY, BODY_LEN));
    CHECK(strstr(x->msgs, "Da luu log van vao downloads/g.log (") != NULL);
    CHECK(dl_count() == 1);
}

static void test_split_everywhere(void)
{
    char s[512];
    size_t n = make_stream(s, sizeof s, "g.log", BODY, BODY_LEN);
    Rx x;
    for (size_t cut = 0; cut <= n; cut++) {
        dl_clean();
        rx_init(&x);
        rx_feed(&x, s, cut);
        rx_feed(&x, s + cut, n - cut);
        check_saved(&x);
    }
    dl_clean();
    rx_init(&x);
    for (size_t i = 0; i < n; i++) rx_feed(&x, s + i, 1);
    check_saved(&x);
}

static void test_bad_names(void)
{
    char longname[FILE_NAME_MAX + 2];
    memset(longname, 'a', FILE_NAME_MAX + 1);
    longname[FILE_NAME_MAX + 1] = '\0';
    const char *bad[] = { "../x", "/tmp/x", "..", ".an", "", longname, "a b", "a|b" };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        char s[512];
        size_t n = make_stream(s, sizeof s, bad[i], BODY, BODY_LEN);
        Rx x;
        dl_clean();
        rx_init(&x);
        rx_feed(&x, s, n);
        CHECK(!x.broken);
        CHECK(strcmp(x.lines, "dong A\ndong B\n") == 0);
        CHECK(strstr(x.msgs, "Khong luu duoc file") != NULL);
        CHECK(strstr(x.msgs, "Da luu") == NULL);
        CHECK(dl_count() == 0);
        CHECK(access("x", F_OK) != 0);
    }
    /* ten dai dung 64 ky tu thi hop le */
    longname[FILE_NAME_MAX] = '\0';
    char s[512], path[128];
    size_t n = make_stream(s, sizeof s, longname, "ok", 2);
    Rx x;
    dl_clean();
    rx_init(&x);
    rx_feed(&x, s, n);
    snprintf(path, sizeof path, "%s/%s", DOWNLOAD_DIR, longname);
    CHECK(file_is(path, "ok", 2));
}

static void test_bad_size(void)
{
    const char *bad[] = {
        "EVT|FILE_BEGIN|g|-1", "EVT|FILE_BEGIN|g|12x", "EVT|FILE_BEGIN|g|",
        "EVT|FILE_BEGIN|g|99999999999", "EVT|FILE_BEGIN|g|16777217",
        "EVT|FILE_BEGIN|g| 5", "EVT|FILE_BEGIN|g", "EVT|FILE_BEGIN|",
    };
    dl_clean();
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        FileRecv r;
        char msg[256] = "";
        fr_init(&r);
        CHECK(fr_begin(&r, bad[i], msg, sizeof msg) == -1);
        CHECK(msg[0] != '\0');
        CHECK(fr_want(&r) == 0);
        CHECK(!r.active);
    }
    FileRecv r;
    char msg[256] = "";
    fr_init(&r);
    CHECK(fr_begin(&r, "EVT|CHAT|ROOM|a|FILE_BEGIN", msg, sizeof msg) == 0);
    CHECK(fr_end(&r, "EVT|FILE_END|g", msg, sizeof msg) == 0);
    CHECK(fr_begin(&r, "EVT|FILE_BEGIN|g|16777216", msg, sizeof msg) == 1);
    CHECK(fr_want(&r) == FILE_RECV_MAX);
    fr_abort(&r);
    CHECK(dl_count() == 0);
}

static void test_zero_byte(void)
{
    char s[256];
    size_t n = make_stream(s, sizeof s, "z.log", "", 0);
    Rx x;
    dl_clean();
    rx_init(&x);
    rx_feed(&x, s, n);
    CHECK(file_is(DOWNLOAD_DIR "/z.log", "", 0));
    CHECK(strcmp(x.lines, "dong A\ndong B\n") == 0);
    CHECK(strstr(x.msgs, "(0 byte)") != NULL);
}

static void test_overwrite(void)
{
    char s[256];
    Rx x;
    dl_clean();
    rx_init(&x);
    size_t n = make_stream(s, sizeof s, "o.log", "noi dung cu rat dai", 19);
    rx_feed(&x, s, n);
    n = make_stream(s, sizeof s, "o.log", "moi", 3);
    rx_feed(&x, s, n);
    CHECK(file_is(DOWNLOAD_DIR "/o.log", "moi", 3));
    CHECK(dl_count() == 1);
}

static void test_abort(void)
{
    char s[256];
    size_t n = make_stream(s, sizeof s, "a.log", "0123456789", 10);
    size_t head = (size_t)(strstr(s, "01234") - s);
    Rx x;
    /* dut giua chung, va dut khi du byte nhung chua co FILE_END */
    size_t cuts[] = { head, head + 4, head + 10, head + 15 };
    for (size_t i = 0; i < sizeof cuts / sizeof cuts[0]; i++) {
        CHECK(cuts[i] < n);
        dl_clean();
        rx_init(&x);
        rx_feed(&x, s, cuts[i]);
        CHECK(x.fr.active);
        CHECK(dl_count() == 1);             /* file .part */
        CHECK(access(DOWNLOAD_DIR "/a.log", F_OK) != 0);
        fr_abort(&x.fr);
        fr_abort(&x.fr);                    /* goi lai khong sao */
        CHECK(dl_count() == 0);
        CHECK(!x.fr.active && fr_want(&x.fr) == 0);
    }
}

/* FILE_END sai ten: luong van thang hang. Khong co FILE_END: phai ngat. */
static void test_bad_end(void)
{
    const char *other = "EVT|FILE_BEGIN|a.log|2\nhiEVT|FILE_END|b.log\ndong B\n";
    Rx x;
    dl_clean();
    rx_init(&x);
    rx_feed(&x, other, strlen(other));
    CHECK(!x.broken);
    CHECK(strcmp(x.lines, "dong B\n") == 0);
    CHECK(strstr(x.msgs, "Khong luu duoc file") != NULL);
    CHECK(strstr(x.msgs, "Da luu") == NULL);
    CHECK(dl_count() == 0);

    const char *none = "EVT|FILE_BEGIN|a.log|2\nhi du\nEVT|FILE_END|a.log\n";
    rx_init(&x);
    rx_feed(&x, none, strlen(none));
    CHECK(x.broken);
    CHECK(strcmp(x.lines, "") == 0);
    CHECK(strstr(x.msgs, "Da luu") == NULL);
    CHECK(dl_count() == 0);
}

static void test_no_dir(void)
{
    char s[512];
    size_t n = make_stream(s, sizeof s, "g.log", BODY, BODY_LEN);
    Rx x;
    dl_clean();
    FILE *f = fopen(DOWNLOAD_DIR, "w");
    CHECK(f != NULL);
    if (f != NULL) fclose(f);
    rx_init(&x);
    rx_feed(&x, s, n);
    CHECK(!x.broken);
    CHECK(strcmp(x.lines, "dong A\ndong B\n") == 0);
    CHECK(strstr(x.msgs, "Khong luu duoc file") != NULL);
    CHECK(strstr(x.msgs, "Da luu") == NULL);

    /* dich la thu muc: rename loi, khong de lai .part */
    dl_clean();
    mkdir(DOWNLOAD_DIR, 0755);
    mkdir(DOWNLOAD_DIR "/g.log", 0755);
    rx_init(&x);
    rx_feed(&x, s, n);
    CHECK(strstr(x.msgs, "Khong luu duoc file") != NULL);
    CHECK(dl_count() == 1);
    rmdir(DOWNLOAD_DIR "/g.log");
}

int main(void)
{
    char tmp[] = "/tmp/ww_filerecv_XXXXXX";
    if (mkdtemp(tmp) == NULL || chdir(tmp) != 0) {
        perror("mkdtemp");
        return 1;
    }
    test_split_everywhere();
    test_bad_names();
    test_bad_size();
    test_zero_byte();
    test_overwrite();
    test_abort();
    test_bad_end();
    test_no_dir();
    dl_clean();
    if (chdir("/") == 0) rmdir(tmp);
    printf("test_filerecv: %d/%d PASS\n", g_checks - g_fails, g_checks);
    return g_fails ? 1 : 0;
}
