/* Doi OK|HISTORY|n|id:end:thang:vai:kq:diem,... thanh chu de doc. */
#include "history.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define ENTRY_FIELDS 6      /* id, gio, ben thang, vai, ket qua, diem */

static int all_digits(const char *s)
{
    return *s != '\0' && s[strspn(s, "0123456789")] == '\0';
}

/* Giay Unix -> gio dia phuong. Tra 0 neu khong doi duoc. */
static int format_time(const char *s, char *out, size_t outsz)
{
    if (!all_digits(s)) return 0;
    errno = 0;
    long long v = strtoll(s, NULL, 10);
    time_t t = (time_t)v;
    struct tm tm;
    if (errno != 0 || (long long)t != v || localtime_r(&t, &tm) == NULL) return 0;
    return strftime(out, outsz, "%Y-%m-%d %H:%M", &tm) > 0;
}

/* Them 1 muc vao cuoi out (*len). Tra 0 neu sai dang hoac het cho. item bi cat tai cho. */
static int add_entry(char *item, char *out, size_t outsz, size_t *len)
{
    char *f[ENTRY_FIELDS];
    for (int i = 0; i < ENTRY_FIELDS; i++) {
        f[i] = item;
        char *colon = strchr(item, ':');
        if ((colon == NULL) != (i == ENTRY_FIELDS - 1)) return 0;
        if (colon != NULL) {
            *colon = '\0';
            item = colon + 1;
        }
        if (f[i][0] == '\0') return 0;
    }
    char when[32];
    if (!all_digits(f[0]) || !format_time(f[1], when, sizeof when)) return 0;
    int w = snprintf(out + *len, outsz - *len, "\n  #%s  %s  thang: %s  vai: %s  %s  %s",
                     f[0], when, f[2], f[3], f[4], f[5]);
    if (w < 0 || (size_t)w >= outsz - *len) return 0;
    *len += (size_t)w;
    return 1;
}

int history_format(const char *line, char *out, size_t outsz)
{
    static const char PFX[] = "OK|HISTORY|";
    if (strncmp(line, PFX, sizeof PFX - 1) != 0) return 0;

    /* ban sao de cat truong; ky tu dieu khien thanh '?' nhu ui_show_line */
    char copy[MAX_LINE + 1];
    int c = snprintf(copy, sizeof copy, "%s", line + sizeof PFX - 1);
    if (c < 0 || (size_t)c >= sizeof copy) return 0;
    for (char *p = copy; *p != '\0'; p++)
        if ((unsigned char)*p < 0x20 || *p == 0x7f) *p = '?';

    char *body = strchr(copy, '|');
    if (body == NULL) return 0;
    *body++ = '\0';
    if (!all_digits(copy) || strchr(body, '|') != NULL) return 0;
    long n = strtol(copy, NULL, 10);

    int w = n == 0 ? snprintf(out, outsz, "Chua co van nao")
                   : snprintf(out, outsz, "Lich su %ld van gan nhat:", n);
    if (w < 0 || (size_t)w >= outsz) return 0;
    size_t len = (size_t)w;

    long count = 0;
    for (char *item = *body ? body : NULL, *next; item != NULL; item = next, count++) {
        next = strchr(item, ',');
        if (next != NULL) *next++ = '\0';
        if (!add_entry(item, out, outsz, &len)) return 0;
    }
    return count == n;
}
