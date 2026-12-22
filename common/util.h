/* Tien ich chung: he so thoi gian WW_TIME_SCALE, dong ho don dieu, byte ngau nhien. */
#ifndef WW_UTIL_H
#define WW_UTIL_H

#include <stddef.h>

double    util_time_scale(void);          /* doc WW_TIME_SCALE 1 lan, cache; loi/<=0 -> 1.0 */
long long util_scaled_ms(int seconds);    /* lam tron(seconds * 1000 * scale), toi thieu 1 */
long long util_now_ms(void);              /* CLOCK_MONOTONIC, mili giay */
int       util_random_bytes(void *buf, size_t n); /* /dev/urandom; 0 = ok, -1 = loi */

#endif
