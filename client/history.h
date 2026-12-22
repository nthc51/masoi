/* Doi OK|HISTORY|... thanh chu de doc, gio dia phuong. */
#ifndef WW_CLIENT_HISTORY_H
#define WW_CLIENT_HISTORY_H

#include <stddef.h>

#include "../common/config.h"

/* du cho HISTORY_SIZE muc dai nhat */
#define HISTORY_TEXT_MAX (HISTORY_SIZE * 128 + 64)

/* Tra 1 va ghi chuoi nhieu dong vao out neu line la OK|HISTORY| dung dang.
 * Tra 0 neu khong phai, sai dang hoac khong vua out (in nguyen dong nhu thuong). */
int history_format(const char *line, char *out, size_t outsz);

#endif
