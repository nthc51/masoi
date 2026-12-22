#include <string.h>
#include <strings.h>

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

/* ---- tach truong + bang lenh ---- */
int proto_split(char *line, char **fields, int max_fields)
{
    if (line == NULL || fields == NULL || max_fields < 1) return 0;
    int n = 0;
    char *p = line;
    for (;;) {
        fields[n++] = p;
        if (n >= max_fields) break;      /* truong cuoi lay het phan con lai */
        char *sep = strchr(p, '|');
        if (sep == NULL) break;
        *sep = '\0';
        p = sep + 1;
    }
    return n;
}

static const CmdInfo g_cmds[CMD__COUNT] = {
#define X(n, a, b, c, d) { #n, a, b, c, d },
    PROTO_COMMANDS(X)
#undef X
};

const CmdInfo *proto_cmd_info(CmdId id)
{
    if ((int)id < 0 || (int)id >= CMD__COUNT) return NULL;
    return &g_cmds[id];
}

int proto_find_cmd(const char *name)
{
    if (name == NULL) return -1;
    for (int i = 0; i < CMD__COUNT; i++)
        if (strcmp(g_cmds[i].name, name) == 0) return i;
    return -1;
}

static const char *const g_role_names[ROLE__COUNT] = {
#define X(n) #n,
    ROLE_SPECIALS(X)
#undef X
};

const char *proto_role_name(SpecialRole r)
{
    if ((int)r < 0 || (int)r >= ROLE__COUNT) return NULL;
    return g_role_names[r];
}

int proto_find_role(const char *s)
{
    if (s == NULL) return -1;
    for (int i = 0; i < ROLE__COUNT; i++)
        if (strcasecmp(g_role_names[i], s) == 0) return i;
    return -1;
}

static const char *const g_phase_names[PHASE__COUNT] = {
#define X(n) #n,
    GAME_PHASES(X)
#undef X
};

const char *proto_phase_name(GamePhase p)
{
    if ((int)p < 0 || (int)p >= PHASE__COUNT) return NULL;
    return g_phase_names[p];
}
