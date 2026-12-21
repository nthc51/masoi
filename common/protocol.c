#include "protocol.h"

void lb_init(LineBuf *lb)
{
    lb->len = 0;
    lb->discarding = 0;
    lb->buf[0] = '\0';
}

/* Ket thuc 1 dong: bo '\r' cuoi, goi fn neu khong rong. Tra gia tri cua fn. */
static int emit_line(LineBuf *lb, line_fn fn, void *ctx)
{
    size_t len = lb->len;
    lb->len = 0;
    if (len > 0 && lb->buf[len - 1] == '\r') len--;
    if (len == 0) return 0;
    lb->buf[len] = '\0';
    return fn(ctx, lb->buf, 0);
}

size_t lb_feed(LineBuf *lb, const char *data, size_t n, line_fn fn, void *ctx)
{
    for (size_t i = 0; i < n; i++) {
        char c = data[i];
        if (c == '\n') {
            int stop = 0;
            if (lb->discarding) lb->discarding = 0;
            else stop = emit_line(lb, fn, ctx);
            if (stop) return i + 1;
            continue;
        }
        if (lb->discarding) continue;
        if (lb->len == MAX_LINE) {
            /* byte thu MAX_LINE+1 (tinh ca '\r') -> qua dai, khong doi '\n'.
             * Khong xet rieng '\r' de ket qua khong phu thuoc cach chia goi. */
            lb->len = 0;
            lb->discarding = 1;
            if (fn(ctx, NULL, 1)) return i + 1;
            continue;
        }
        lb->buf[lb->len++] = c;
    }
    return n;
}
