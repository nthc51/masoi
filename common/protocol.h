/* Giao thuc dung chung cho server va client.
 * Moi thong diep khai bao MOT lan o day; PROTOCOL.md mo ta dung noi dung file nay. */
#ifndef WW_PROTOCOL_H
#define WW_PROTOCOL_H

#include <stddef.h>
#include "config.h"

/* ---- Tach dong tu luong byte TCP ----
 * Gom byte vao bo dem, tach theo '\n', bo '\r' cuoi dong, bo qua dong rong.
 * Dong dai hon MAX_LINE byte (khong tinh '\n', co tinh '\r'): bao too_long
 * dung 1 lan ngay khi vuot, roi bo den het '\n'. */
typedef struct {
    char   buf[MAX_LINE + 1];   /* phan dong dang gom (chua gap '\n') */
    size_t len;
    int    discarding;          /* dang bo phan con lai cua dong qua dai */
} LineBuf;

/* too_long=1 -> line==NULL. Tra 0 de tiep tuc, khac 0 de dung ngay. */
typedef int (*line_fn)(void *ctx, char *line, int too_long);

void   lb_init(LineBuf *lb);
/* Tra ve so byte da tieu thu (< n neu fn yeu cau dung). */
size_t lb_feed(LineBuf *lb, const char *data, size_t n, line_fn fn, void *ctx);

#endif
