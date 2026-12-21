/* Bang lenh go tay cua client (buoc 1: /ping, /quit, /raw, /help). */
#include "commands.h"

#include <stdio.h>
#include <string.h>

#include "../common/config.h"

static const char HELP_TEXT[] =
    "Lenh: /ping  /raw <dong giao thuc>  /help  /quit\n"
    "Dong khong bat dau bang '/' duoc gui thanh CHAT.";

/* Ghi thong bao vao out, tra ve act. */
static ClAction say(ClAction act, char *out, size_t outsz, const char *msg)
{
    if (outsz > 0) snprintf(out, outsz, "%s", msg);
    return act;
}

/* Ghep prefix+body vao out. Vuot MAX_LINE hoac khong vua out -> CL_LOCAL_ERR,
 * khong bao gio gui dong bi cat. */
static ClAction emit(char *out, size_t outsz, const char *prefix, const char *body)
{
    size_t need = strlen(prefix) + strlen(body);
    if (need > MAX_LINE || need >= outsz)
        return say(CL_LOCAL_ERR, out, outsz, "Dong qua dai, khong gui");
    snprintf(out, outsz, "%s%s", prefix, body);
    return CL_SEND;
}

/* So ten lenh: word = phan sau '/' toi dau cach dau tien (wlen byte). */
static int is_cmd(const char *word, size_t wlen, const char *name)
{
    return strlen(name) == wlen && memcmp(word, name, wlen) == 0;
}

ClAction cmd_translate(const char *input, char *out, size_t outsz)
{
    if (outsz > 0) out[0] = '\0';
    if (input == NULL || input[0] == '\0') return CL_NONE;
    if (input[0] != '/') return emit(out, outsz, "CHAT|", input);

    const char *word = input + 1;
    size_t wlen = strcspn(word, " ");
    const char *arg = word + wlen;
    while (*arg == ' ') arg++;

    if (is_cmd(word, wlen, "ping")) return emit(out, outsz, "PING", "");
    if (is_cmd(word, wlen, "quit")) return CL_QUIT;
    if (is_cmd(word, wlen, "help")) return say(CL_NONE, out, outsz, HELP_TEXT);
    if (is_cmd(word, wlen, "raw")) {
        if (*arg == '\0') return say(CL_LOCAL_ERR, out, outsz, "Dung: /raw <dong giao thuc>");
        return emit(out, outsz, "", arg);
    }
    return say(CL_LOCAL_ERR, out, outsz, "Lenh khong ro, go /help");
}
