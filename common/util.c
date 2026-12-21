#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>

#include "util.h"

double util_time_scale(void)
{
    static int    loaded = 0;
    static double scale = 1.0;
    if (!loaded) {
        loaded = 1;
        const char *e = getenv("WW_TIME_SCALE");
        if (e != NULL) {
            char *end = NULL;
            errno = 0;
            double v = strtod(e, &end);
            /* isfinite loai nan/inf; chuoi rac hoac <= 0 -> giu 1.0 */
            if (errno == 0 && end != e && *end == '\0' && isfinite(v) && v > 0)
                scale = v;
        }
    }
    return scale;
}

long long util_scaled_ms(int seconds)
{
    double ms = (double)seconds * 1000.0 * util_time_scale();
    if (ms > 9e15) ms = 9e15;   /* tranh tran llround */
    long long r = (long long)(ms + 0.5);   /* khong dung llround: tranh -lm */
    return r < 1 ? 1 : r;
}

long long util_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
