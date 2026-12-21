/* Gom danh sach online nhieu dong thanh 1 dong hien thi. */
#include "online.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void online_init(OnlineAcc *a)
{
    memset(a, 0, sizeof *a);
}

static void reset(OnlineAcc *a)
{
    a->next = 0;
    a->total = 0;
    a->count = 0;
}

/* "i/n" -> i, n. Tra 0 neu sai dinh dang. */
static int parse_idx(const char *s, size_t len, int *i, int *n)
{
    char tmp[32];
    if (len == 0 || len >= sizeof tmp) return 0;
    memcpy(tmp, s, len);
    tmp[len] = '\0';
    char *end = NULL;
    long x = strtol(tmp, &end, 10);
    if (end == tmp || *end != '/') return 0;
    char *end2 = NULL;
    long y = strtol(end + 1, &end2, 10);
    if (end2 == end + 1 || *end2 != '\0') return 0;
    if (x < 1 || y < 1 || x > y || y > 100000) return 0;
    *i = (int)x;
    *n = (int)y;
    return 1;
}

/* Them cac ten (cach nhau ',') vao bo dem; ten thua (qua 200) hoac qua dai bi bo. */
static void add_names(OnlineAcc *a, const char *p)
{
    while (*p != '\0') {
        size_t l = strcspn(p, ",");
        if (l > 0 && l < sizeof a->names[0] && a->count < ONLINE_MAX_NAMES) {
            memcpy(a->names[a->count], p, l);
            a->names[a->count][l] = '\0';
            a->count++;
        }
        p += l;
        if (*p == ',') p++;
    }
}

static void format_result(const OnlineAcc *a, char *out, size_t outsz)
{
    size_t len = 0;
    int w = snprintf(out, outsz, "Online (%d): ", a->count);
    if (w > 0) len = (size_t)w < outsz ? (size_t)w : outsz - 1;
    for (int k = 0; k < a->count && len + 1 < outsz; k++) {
        w = snprintf(out + len, outsz - len, "%s%s", k ? ", " : "", a->names[k]);
        if (w < 0) break;
        len += (size_t)w < outsz - len ? (size_t)w : outsz - len - 1;
    }
}

int online_feed(OnlineAcc *a, const char *line, char *out, size_t outsz, int *done)
{
    static const char PFX[] = "OK|ONLINE|";
    *done = 0;
    if (strncmp(line, PFX, sizeof PFX - 1) != 0) return 0;

    const char *rest = line + sizeof PFX - 1;
    const char *bar = strchr(rest, '|');
    int i = 0, n = 0;
    if (bar == NULL || !parse_idx(rest, (size_t)(bar - rest), &i, &n)) {
        reset(a);                       /* dong hong: bo dot dang gom */
        return 1;
    }
    if (i == 1) {                       /* bat dau (hoac bat dau lai) dot moi */
        reset(a);
    } else if (a->next != i || a->total != n) {
        reset(a);                       /* lech thu tu: bo, doi dot moi */
        return 1;
    }
    a->total = n;
    a->next = i + 1;
    add_names(a, bar + 1);
    if (i == n) {
        format_result(a, out, outsz);
        reset(a);
        *done = 1;
    }
    return 1;
}
