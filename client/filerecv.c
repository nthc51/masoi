/* Nhan file theo so byte. Loi ghi/ten xau: van doc bo du so byte de khong
 * lech luong, bao loi o FILE_END. */
#include "filerecv.h"

#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "../common/config.h"
#include "../common/protocol.h"

#define BEGIN_PRE "EVT|" EV_FILE_BEGIN "|"
#define END_PRE   "EVT|" EV_FILE_END "|"

void fr_init(FileRecv *r)
{
    memset(r, 0, sizeof *r);
}

/* Ghi nho loi dau tien, dong va xoa file tam (cac byte sau doc bo). */
static void fail(FileRecv *r, const char *why)
{
    if (r->err[0] == '\0') snprintf(r->err, sizeof r->err, "%s", why);
    if (r->fp != NULL) {
        fclose(r->fp);
        r->fp = NULL;
        unlink(r->part);
    }
}

/* [A-Za-z0-9_.-]{1,64}, khong bat dau bang '.' */
static int name_ok(const char *s, size_t n)
{
    static const char ok[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                             "abcdefghijklmnopqrstuvwxyz0123456789_.-";
    if (n < 1 || n > FILE_NAME_MAX || s[0] == '.') return 0;
    for (size_t i = 0; i < n; i++)
        if (s[i] == '\0' || strchr(ok, s[i]) == NULL) return 0;
    return 1;
}

/* Chi chu so, toi da FILE_RECV_MAX. Tra -1 neu sai. */
static int parse_size(const char *s, size_t *out)
{
    size_t v = 0;
    if (*s == '\0') return -1;
    for (; *s != '\0'; s++) {
        if (*s < '0' || *s > '9') return -1;
        v = v * 10 + (size_t)(*s - '0');
        if (v > FILE_RECV_MAX) return -1;
    }
    *out = v;
    return 0;
}

static void open_part(FileRecv *r)
{
    if (mkdir(DOWNLOAD_DIR, 0755) != 0 && errno != EEXIST) {
        fail(r, strerror(errno));
        return;
    }
    snprintf(r->part, sizeof r->part, "%s/%s.part.%ld",
             DOWNLOAD_DIR, r->name, (long)getpid());
    r->fp = fopen(r->part, "wb");
    if (r->fp == NULL) fail(r, strerror(errno));
}

int fr_begin(FileRecv *r, const char *line, char *msg, size_t cap)
{
    if (strncmp(line, BEGIN_PRE, sizeof BEGIN_PRE - 1) != 0) return 0;
    const char *name = line + sizeof BEGIN_PRE - 1;
    const char *sep = strrchr(name, '|');
    size_t size = 0;
    if (sep == NULL || parse_size(sep + 1, &size) != 0) {
        snprintf(msg, cap, "Server gui FILE_BEGIN sai dinh dang, ngat ket noi");
        return -1;
    }
    fr_init(r);
    r->active = 1;
    r->size = r->left = size;
    size_t n = (size_t)(sep - name);
    if (!name_ok(name, n)) {
        fail(r, "ten file khong hop le");
    } else {
        memcpy(r->name, name, n);        /* r->name da xoa trang boi fr_init */
        open_part(r);
    }
    return 1;
}

size_t fr_want(const FileRecv *r)
{
    return r->left;
}

size_t fr_feed(FileRecv *r, const char *d, size_t n)
{
    if (n > r->left) n = r->left;
    if (r->fp != NULL && fwrite(d, 1, n, r->fp) != n) fail(r, strerror(errno));
    r->left -= n;
    return n;
}

/* Dong file tam va doi ten thanh file dich. */
static void save(FileRecv *r, char *path, size_t cap)
{
    snprintf(path, cap, "%s/%s", DOWNLOAD_DIR, r->name);
    int bad = fclose(r->fp) != 0;
    r->fp = NULL;
    if (bad || rename(r->part, path) != 0) {
        fail(r, strerror(errno));
        unlink(r->part);
    }
}

int fr_end(FileRecv *r, const char *line, char *msg, size_t cap)
{
    if (!r->active) return 0;
    if (strncmp(line, END_PRE, sizeof END_PRE - 1) != 0) {
        fr_abort(r);
        snprintf(msg, cap, "Khong thay FILE_END sau du lieu file, ngat ket noi");
        return -1;
    }
    if (r->err[0] == '\0' && strcmp(line + sizeof END_PRE - 1, r->name) != 0)
        fail(r, "FILE_END khong khop ten file");
    char path[sizeof DOWNLOAD_DIR + FILE_NAME_MAX + 1] = "";
    if (r->err[0] == '\0') save(r, path, sizeof path);
    if (r->err[0] == '\0')
        snprintf(msg, cap, "Da luu log van vao %s (%zu byte)", path, r->size);
    else
        snprintf(msg, cap, "Khong luu duoc file: %s", r->err);
    r->active = 0;
    return 1;
}

void fr_abort(FileRecv *r)
{
    if (r->fp != NULL) fail(r, "bi huy");
    r->active = 0;
    r->left = 0;
}
