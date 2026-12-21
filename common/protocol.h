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

/* ---- Tach truong ---- */
#define PROTO_MAX_FIELDS 8
/* Tach tai cho theo '|'. Chi tach toi da max_fields truong;
 * truong cuoi lay het phan con lai (co the chua '|'). Tra ve so truong
 * (0 neu line NULL hoac max_fields < 1). */
int proto_split(char *line, char **fields, int max_fields);

/* ---- Bang lenh client -> server (khai bao MOT lan) ----
 * X(TEN, so_truong_toi_thieu, so_truong_toi_da, auth); so truong KHONG tinh
 * ten lenh; auth = 1 neu can dang nhap. Buoc sau chi them dong vao day. */
#define PROTO_COMMANDS(X) \
    X(PING,        0, 0, 0) \
    X(REGISTER,    2, 2, 0) \
    X(LOGIN,       2, 2, 0) \
    X(LOGOUT,      0, 0, 1) \
    X(CHPASS,      2, 2, 1) \
    X(PROFILE,     0, 1, 1) \
    X(LEADERBOARD, 0, 0, 1) \
    X(ONLINE,      0, 0, 1)

typedef enum {
#define X(n, a, b, c) CMD_##n,
    PROTO_COMMANDS(X)
#undef X
    CMD__COUNT
} CmdId;

typedef struct { const char *name; int min_args; int max_args; int auth; } CmdInfo;
/* NULL neu id ngoai khoang. */
const CmdInfo *proto_cmd_info(CmdId id);
/* Tra CmdId hoac -1; phan biet hoa thuong. */
int proto_find_cmd(const char *name);

/* Ma loi + ten phan hoi dung chung */
#define E_UNKNOWN_CMD   "UNKNOWN_CMD"
#define E_BAD_FIELDS    "BAD_FIELDS"
#define E_LINE_TOO_LONG "LINE_TOO_LONG"
#define E_SERVER_FULL   "SERVER_FULL"
#define PROTO_NO_CMD    "-"      /* dung khi khong xac dinh duoc lenh */
#define R_PONG          "PONG"

/* Ma loi tai khoan / phien (buoc 2) */
#define E_AUTH_REQUIRED     "AUTH_REQUIRED"
#define E_BAD_USERNAME      "BAD_USERNAME"
#define E_BAD_PASSWORD      "BAD_PASSWORD"
#define E_USER_EXISTS       "USER_EXISTS"
#define E_LOGIN_FAILED      "LOGIN_FAILED"
#define E_LOCKED            "LOCKED"
#define E_ALREADY_LOGGED_IN "ALREADY_LOGGED_IN"
#define E_WRONG_PASSWORD    "WRONG_PASSWORD"
#define E_NO_SUCH_USER      "NO_SUCH_USER"
#define E_INTERNAL          "INTERNAL"

/* Su kien server day (EVT|<LOAI>|...) */
#define EV_KICKED           "KICKED"

#endif
