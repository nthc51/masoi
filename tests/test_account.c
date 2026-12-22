/* Unit test cho server/account.c (khong can mang). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include "../common/config.h"
#include "../server/account.h"

static int g_checks, g_fails;

#define CHECK(cond) do { \
        g_checks++; \
        if (!(cond)) { g_fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

/* ---- tien ich: thu muc tam, doc/ghi file ---- */
static char g_dir[64];
static char g_path[128];

static void tmp_begin(void)
{
    snprintf(g_dir, sizeof g_dir, "/tmp/wwacc.XXXXXX");
    if (!mkdtemp(g_dir)) { perror("mkdtemp"); exit(2); }
    snprintf(g_path, sizeof g_path, "%s/accounts.txt", g_dir);
}

static void tmp_end(void)
{
    char cmd[256];
    acc_free();
    chmod(g_dir, 0700);
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", g_dir);
    if (system(cmd) != 0) printf("warn: cleanup failed\n");
}

static void write_file(const char *content)
{
    FILE *f = fopen(g_path, "w");
    if (!f) { perror("fopen"); exit(2); }
    fputs(content, f);
    fclose(f);
}

static int read_file(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "r");
    size_t n;
    if (!f) return -1;
    n = fread(buf, 1, cap - 1, f);
    buf[n] = 0;
    fclose(f);
    return (int)n;
}

static int count_lines(const char *s)
{
    int n = 0;
    for (; *s; s++) if (*s == '\n') n++;
    return n;
}

static int exists(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0;
}

/* ---- test ---- */
static void test_valid_username(void)
{
    CHECK(acc_valid_username("bob"));
    CHECK(acc_valid_username("Bob_123"));
    CHECK(acc_valid_username("12345678901234567890"));
    CHECK(!acc_valid_username(""));
    CHECK(!acc_valid_username("ab"));
    CHECK(!acc_valid_username("123456789012345678901"));
    CHECK(!acc_valid_username("bo b"));
    CHECK(!acc_valid_username("bo:b"));
    CHECK(!acc_valid_username("bo|b"));
    CHECK(!acc_valid_username("b\xc3\xb4"));
    CHECK(!acc_valid_username("bob\r"));
}

static void test_valid_password(void)
{
    char p64[65], p65[66];
    memset(p64, 'a', 64); p64[64] = 0;
    memset(p65, 'a', 65); p65[65] = 0;
    CHECK(acc_valid_password("abcdef"));
    CHECK(acc_valid_password(p64));
    CHECK(acc_valid_password("pa:ss!"));
    CHECK(!acc_valid_password("abcde"));
    CHECK(!acc_valid_password(p65));
    CHECK(!acc_valid_password("pass word"));
    CHECK(!acc_valid_password("pass|wd"));
}

static void test_register_and_hash(void)
{
    char buf[2048], h1[128], h2[128];
    const char *p;
    int i, ok = 1;
    tmp_begin();
    CHECK(acc_init(g_path, 60000, NULL) == 0);
    CHECK(acc_register("Bob", "secret1", 1700000000) == ACC_OK);
    CHECK(read_file(g_path, buf, sizeof buf) > 0);
    CHECK(count_lines(buf) == 1);
    CHECK(strncmp(buf, "Bob:$6$", 7) == 0);
    for (i = 0; i < 16; i++) {
        char c = buf[7 + i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
              (c >= 'a' && c <= 'z') || c == '.' || c == '/')) ok = 0;
    }
    CHECK(ok);
    CHECK(buf[7 + 16] == '$');
    p = strstr(buf, ":0:0:0:0:1700000000\n");
    CHECK(p != NULL);
    {
        char tmp[160];
        snprintf(tmp, sizeof tmp, "%s.tmp", g_path);
        CHECK(!exists(tmp));
    }
    CHECK(acc_register("Eve", "secret1", 1700000001) == ACC_OK);
    snprintf(h1, sizeof h1, "%s", acc_get(acc_find("Bob"))->hash);
    snprintf(h2, sizeof h2, "%s", acc_get(acc_find("Eve"))->hash);
    CHECK(strcmp(h1, h2) != 0);
    CHECK(acc_register("x", "secret1", 1) == ACC_BAD_USERNAME);
    CHECK(acc_register("carol", "short", 1) == ACC_BAD_PASSWORD);
    tmp_end();
}

static void test_case_insensitive(void)
{
    int i;
    tmp_begin();
    acc_init(g_path, 60000, NULL);
    CHECK(acc_register("Bob", "secret1", 1) == ACC_OK);
    CHECK(acc_register("bob", "secret1", 1) == ACC_EXISTS);
    CHECK(acc_register("BOB", "secret1", 1) == ACC_EXISTS);
    i = acc_find("bOb");
    CHECK(i >= 0);
    CHECK(acc_get(i) && strcmp(acc_get(i)->name, "Bob") == 0);
    CHECK(acc_find("nobody") == -1);
    CHECK(acc_get(-1) == NULL);
    CHECK(acc_get(acc_count()) == NULL);
    tmp_end();
}

static void test_login(void)
{
    int idx = -1;
    long long wait = 0;
    tmp_begin();
    acc_init(g_path, 60000, NULL);
    acc_register("Bob", "secret1", 1);
    CHECK(acc_login("bob", "secret1", 1000, &idx, &wait) == ACC_OK);
    CHECK(idx == acc_find("Bob"));
    CHECK(acc_login("Bob", "wrong11", 1000, &idx, &wait) == ACC_FAILED);
    CHECK(acc_login("nobody", "secret1", 1000, &idx, &wait) == ACC_FAILED);
    tmp_end();
}

static void test_lockout(void)
{
    int idx = -1, i;
    long long wait = 0;
    tmp_begin();
    acc_init(g_path, 60000, NULL);
    acc_register("Bob", "secret1", 1);
    for (i = 0; i < 4; i++)
        CHECK(acc_login("Bob", "wrong11", 1000, &idx, &wait) == ACC_FAILED);
    CHECK(acc_login("Bob", "wrong11", 1000, &idx, &wait) == ACC_FAILED);
    CHECK(acc_login("Bob", "secret1", 1000, &idx, &wait) == ACC_LOCKED);
    CHECK(wait == 60000);
    CHECK(acc_login("Bob", "secret1", 60999, &idx, &wait) == ACC_LOCKED);
    CHECK(wait == 1);
    CHECK(acc_login("Bob", "secret1", 61000, &idx, &wait) == ACC_OK);
    for (i = 0; i < 4; i++)
        CHECK(acc_login("Bob", "wrong11", 70000, &idx, &wait) == ACC_FAILED);
    CHECK(acc_login("Bob", "secret1", 70000, &idx, &wait) == ACC_OK);
    for (i = 0; i < 10; i++)
        CHECK(acc_login("ghost", "wrong11", 80000, &idx, &wait) == ACC_FAILED);
    CHECK(acc_login("Bob", "secret1", 80000, &idx, &wait) == ACC_OK);
    tmp_end();
}

static void test_chpass(void)
{
    int idx = -1, i;
    long long wait = 0;
    tmp_begin();
    acc_init(g_path, 60000, NULL);
    acc_register("Bob", "secret1", 1);
    i = acc_find("Bob");
    /* sai mat khau cu nhieu lan: khong tang fails, khong khoa */
    for (int k = 0; k < 6; k++)
        CHECK(acc_chpass(i, "nope123", "newpass1") == ACC_WRONG_OLD);
    CHECK(acc_login("Bob", "secret1", 1000, &idx, &wait) == ACC_OK);
    CHECK(acc_chpass(i, "secret1", "bad pass") == ACC_BAD_PASSWORD);
    CHECK(acc_chpass(i, "secret1", "newpass1") == ACC_OK);
    CHECK(acc_login("Bob", "secret1", 2000, &idx, &wait) == ACC_FAILED);
    CHECK(acc_login("Bob", "newpass1", 2000, &idx, &wait) == ACC_OK);
    acc_free();
    CHECK(acc_init(g_path, 60000, NULL) == 1);
    CHECK(acc_login("Bob", "secret1", 3000, &idx, &wait) == ACC_FAILED);
    CHECK(acc_login("Bob", "newpass1", 3000, &idx, &wait) == ACC_OK);
    tmp_end();
}

static void test_load_bad_lines(void)
{
    char long_line[700], content[2048], buf[4096];
    int bad = -1;
    memset(long_line, 'z', 600); long_line[600] = 0;
    snprintf(content, sizeof content,
        "alice:$6$s$h:1:2:3:4:100\n"
        "bob:$6$s$h:1:2:3:4\n"
        "bob:$6$s$h:1:2:3:4:100:9\n"
        "bob:$6$s$h:x:2:3:4:100\n"
        "bob:$6$s$h:-1:2:3:4:100\n"
        "bob:xyz:1:2:3:4:100\n"
        "a b:$6$s$h:1:2:3:4:100\n"
        "ALICE:$6$s$h:1:2:3:4:100\n"
        "%s\n"
        "carol:$6$s$h:0:0:0:0:5", long_line);
    tmp_begin();
    write_file(content);
    CHECK(acc_init(g_path, 60000, &bad) == 2);
    CHECK(acc_count() == 2);
    CHECK(bad == 8);
    CHECK(acc_find("carol") >= 0);
    CHECK(acc_register("dave", "secret1", 7) == ACC_OK);
    CHECK(read_file(g_path, buf, sizeof buf) > 0);
    CHECK(count_lines(buf) == 3);
    CHECK(strstr(buf, "alice:$6$s$h:1:2:3:4:100\n") != NULL);
    CHECK(strstr(buf, "carol:$6$s$h:0:0:0:0:5\n") != NULL);
    tmp_end();
}

static void test_load_missing_file(void)
{
    int bad = -1;
    CHECK(acc_init("/tmp/wwacc_no_such_dir_xyz/accounts.txt", 60000, &bad) == 0);
    CHECK(acc_count() == 0);
    CHECK(bad == 0);
    acc_free();
}

static void test_save_io_error(void)
{
    int idx = -1;
    long long wait = 0;
    CHECK(acc_init("/tmp/wwacc_no_such_dir_xyz/accounts.txt", 60000, NULL) == 0);
    CHECK(acc_register("Bob", "secret1", 1) == ACC_IO);
    CHECK(acc_count() == 0);
    acc_free();

    if (geteuid() == 0) { printf("SKIP chmod part of test_save_io_error (root)\n"); return; }
    tmp_begin();
    acc_init(g_path, 60000, NULL);
    CHECK(acc_register("Bob", "secret1", 1) == ACC_OK);
    chmod(g_dir, 0500);
    CHECK(acc_chpass(acc_find("Bob"), "secret1", "newpass1") == ACC_IO);
    CHECK(acc_login("Bob", "secret1", 1000, &idx, &wait) == ACC_OK);
    CHECK(acc_login("Bob", "newpass1", 1000, &idx, &wait) == ACC_FAILED);
    CHECK(acc_register("Eve", "secret1", 1) == ACC_IO);
    CHECK(acc_count() == 1);
    tmp_end();
}

static void test_record_results(void)
{
    char buf[1024];
    tmp_begin();
    write_file("ann:$6$aaaa$hhhh:5:1:2:3:100\n"
               "bob:$6$aaaa$hhhh:0:0:1:1:100\n"
               "cid:$6$aaaa$hhhh:2:0:0:0:100\n");
    CHECK(acc_init(g_path, 60000, NULL) == 3);
    const char *names[4] = { "ann", "nobody", "BOB", "cid" };
    const int won[4]     = { 1, 1, 0, 0 };
    const int score[4]   = { 8, 50, 0, 1 };
    CHECK(acc_record_results(names, won, score, 4) == ACC_OK);
    for (int pass = 0; pass < 2; pass++) {
        const Account *a = acc_get(acc_find("ann"));
        CHECK(a && a->score == 8 && a->wins == 2 && a->losses == 2 && a->games == 4);
        a = acc_get(acc_find("bob"));
        CHECK(a && a->score == 0 && a->wins == 0 && a->losses == 2 && a->games == 2);
        a = acc_get(acc_find("cid"));
        CHECK(a && a->score == 1 && a->wins == 0 && a->losses == 1 && a->games == 1);
        CHECK(acc_count() == 3 && acc_find("nobody") < 0);
        CHECK(acc_init(g_path, 60000, NULL) == 3);      /* nap lai tu file */
    }
    CHECK(read_file(g_path, buf, sizeof buf) > 0 && count_lines(buf) == 3);
    tmp_end();

    /* loi ghi: ACC_IO nhung bo nho van doi */
    if (geteuid() == 0) { printf("SKIP chmod part of test_record_results (root)\n"); return; }
    tmp_begin();
    write_file("ann:$6$aaaa$hhhh:5:1:2:3:100\n");
    CHECK(acc_init(g_path, 60000, NULL) == 1);
    chmod(g_dir, 0500);
    CHECK(acc_record_results(names, won, score, 1) == ACC_IO);
    CHECK(acc_get(0)->score == 8 && acc_get(0)->games == 4);
    tmp_end();
}

static void test_unreadable_file(void)
{
    char buf[512];
    if (geteuid() == 0) { printf("SKIP test_unreadable_file (root)\n"); return; }
    tmp_begin();
    write_file("alice:$6$s$h:1:2:3:4:100\n");
    chmod(g_path, 0000);
    CHECK(acc_init(g_path, 60000, NULL) == -1);
    CHECK(acc_count() == 0);
    CHECK(acc_register("Bob", "secret1", 1) == ACC_IO);
    CHECK(acc_chpass(0, "secret1", "newpass1") != ACC_OK);
    chmod(g_path, 0600);
    CHECK(read_file(g_path, buf, sizeof buf) > 0);
    CHECK(strcmp(buf, "alice:$6$s$h:1:2:3:4:100\n") == 0);
    tmp_end();
}

static void test_file_mode(void)
{
    struct stat st;
    tmp_begin();
    acc_init(g_path, 60000, NULL);
    CHECK(acc_register("Bob", "secret1", 1) == ACC_OK);
    CHECK(stat(g_path, &st) == 0);
    CHECK((st.st_mode & 0777) == 0600);
    tmp_end();
}

static void test_top(void)
{
    /* 12 tai khoan; hoa diem + hoa wins de thu quy tac sap */
    const char *names[12]  = {"u01","u02","u03","u04","u05","u06","u07","u08","u09","u10","u11","u12"};
    const int   score[12]  = { 5, 9, 9, 9, 0, 12, 3, 9, 7, 7, 1, 2 };
    const int   wins[12]   = { 1, 2, 3, 3, 0,  4, 1, 3, 2, 2, 0, 0 };
    char content[2048];
    int out[10], n, i, len = 0;
    /* ky vong: u06(12), {u03,u04,u08}(9,w3: ten tang), u02(9,w2), u09,u10(7), u01(5), u07(3), u12(2) */
    const char *want[10] = {"u06","u03","u04","u08","u02","u09","u10","u01","u07","u12"};
    content[0] = 0;
    for (i = 0; i < 12; i++)
        len += snprintf(content + len, sizeof content - len,
                        "%s:$6$s$h:%d:%d:0:0:1\n", names[i], score[i], wins[i]);
    tmp_begin();
    write_file(content);
    CHECK(acc_init(g_path, 60000, NULL) == 12);
    n = acc_top(out, 10);
    CHECK(n == 10);
    for (i = 0; i < n; i++)
        CHECK(strcmp(acc_get(out[i])->name, want[i]) == 0);
    tmp_end();
}

static void test_crlf_file(void)
{
    char buf[1024];
    int bad = -1;
    tmp_begin();
    write_file("alice:$6$s$h:1:2:3:4:100\r\nbob:$6$s$h:0:0:0:0:5\r\n");
    CHECK(acc_init(g_path, 60000, &bad) == 2);
    CHECK(acc_count() == 2 && bad == 0);
    CHECK(acc_register("dave", "secret1", 7) == ACC_OK);
    CHECK(read_file(g_path, buf, sizeof buf) > 0);
    CHECK(count_lines(buf) == 3);
    CHECK(strstr(buf, "alice:$6$s$h:1:2:3:4:100\n") != NULL);
    CHECK(strstr(buf, "bob:$6$s$h:0:0:0:0:5\n") != NULL);
    tmp_end();
}

static void test_read_error(void)
{
    char dir[160];
    tmp_begin();
    snprintf(dir, sizeof dir, "%s/adir", g_dir);
    CHECK(mkdir(dir, 0700) == 0);
    /* fopen thu muc thanh cong, getc loi EISDIR: khong duoc coi la EOF */
    CHECK(acc_init(dir, 60000, NULL) == -1);
    CHECK(acc_count() == 0);
    CHECK(acc_register("Bob", "secret1", 1) == ACC_IO);
    tmp_end();
}

int main(void)
{
    test_valid_username();
    test_valid_password();
    test_register_and_hash();
    test_case_insensitive();
    test_login();
    test_lockout();
    test_chpass();
    test_load_bad_lines();
    test_load_missing_file();
    test_save_io_error();
    test_unreadable_file();
    test_file_mode();
    test_top();
    test_record_results();
    test_crlf_file();
    test_read_error();
    printf("test_account: %d/%d %s\n", g_checks - g_fails, g_checks,
           g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
