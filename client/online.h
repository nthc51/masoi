/* Gom cac dong OK|ONLINE|i/n|ten1,ten2,... thanh 1 dong hien thi. */
#ifndef WW_CLIENT_ONLINE_H
#define WW_CLIENT_ONLINE_H

#include <stddef.h>

#define ONLINE_MAX_NAMES 200

typedef struct {
    int  next;                              /* so dong ke tiep mong doi (1-based); 0 = chua bat dau */
    int  total;                             /* n cua dot hien tai */
    int  count;                             /* so ten da gom */
    char names[ONLINE_MAX_NAMES][24];
} OnlineAcc;

void online_init(OnlineAcc *a);

/* Tra 0 neu line khong phai OK|ONLINE| (de in nhu thuong).
 * Tra 1 neu da nuot dong. Khi dot hoan tat (i == n) ghi dong hien thi vao out
 * va *done = 1; nguoc lai *done = 0. */
int online_feed(OnlineAcc *a, const char *line, char *out, size_t outsz, int *done);

#endif
