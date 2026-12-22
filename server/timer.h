/* Danh sach hen gio cua server mot luong: timeout cua poll = han gan nhat.
 * Han la ms don dieu (util_now_ms); module nay khong tu doc dong ho. */
#ifndef WW_TIMER_H
#define WW_TIMER_H

typedef void (*timer_fn)(void *arg, long long now);

int       timer_add(long long deadline_ms, timer_fn fn, void *arg); /* id > 0; 0 neu het bo nho */
void      timer_cancel(int id);                   /* id 0/khong ton tai: bo qua */
long long timer_next(void);                       /* han som nhat; -1 neu rong */
int       timer_poll_timeout(long long now);      /* -1 neu rong, nguoc lai 0..INT_MAX */
/* Goi moi hen gio co han <= now (theo han, roi thu tu them), moi cai 1 lan.
 * Callback duoc them/huy hen gio; hen gio them trong luot nay de luot sau. */
void      timer_run(long long now);
void      timer_free(void);                       /* huy het, giai phong bo nho */

#endif
