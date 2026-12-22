/* In dong nhan duoc va thong bao cua client. */
#include "ui.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../common/config.h"
#include "../common/protocol.h"

#define C_RESET  "\x1b[0m"
#define C_GREEN  "\x1b[32m"
#define C_RED    "\x1b[31m"
#define C_YELLOW "\x1b[33m"
#define C_BLUE   "\x1b[36m"
#define C_GRAY   "\x1b[90m"

#define CHAT_PRE(chan) "EVT|" EV_CHAT "|" chan "|"
#define STARTS(s, lit) (strncmp((s), (lit), sizeof(lit) - 1) == 0)

const char *ui_color_of(const char *line)
{
    if (STARTS(line, CHAT_PRE(CHAN_PUBLIC))) return "";
    if (STARTS(line, CHAT_PRE(CHAN_WOLF))) return C_RED;
    if (STARTS(line, CHAT_PRE(CHAN_DEAD))) return C_GRAY;
    if (STARTS(line, CHAT_PRE(CHAN_ROOM))) return C_BLUE;
    if (strncmp(line, "OK|", 3) == 0) return C_GREEN;
    if (strncmp(line, "ERR|", 4) == 0) return C_RED;
    if (strncmp(line, "EVT|", 4) == 0) return C_YELLOW;
    return "";
}

void ui_show_line(const char *line)
{
    char safe[MAX_LINE + 1];
    size_t n = 0;
    for (; line[n] != '\0' && n < MAX_LINE; n++) {
        unsigned char c = (unsigned char)line[n];
        safe[n] = (c < 0x20 || c == 0x7f) ? '?' : (char)c;
    }
    safe[n] = '\0';

    const char *col = ui_color_of(safe);
    printf("%s%s%s\n", col, safe, col[0] ? C_RESET : "");
    fflush(stdout);
}

void ui_info(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fputs(C_BLUE, stdout);
    vprintf(fmt, ap);
    fputs(C_RESET "\n", stdout);
    va_end(ap);
    fflush(stdout);
}
