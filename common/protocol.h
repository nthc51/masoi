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
 * X(TEN, so_truong_toi_thieu, so_truong_toi_da, auth, tail); so truong KHONG tinh
 * ten lenh; auth = 1 neu can dang nhap. Buoc sau chi them dong vao day. */
#define PROTO_COMMANDS(X) \
    X(PING,        0, 0, 0, 0) \
    X(REGISTER,    2, 2, 0, 0) \
    X(LOGIN,       2, 2, 0, 0) \
    X(LOGOUT,      0, 0, 1, 0) \
    X(CHPASS,      2, 2, 1, 0) \
    X(PROFILE,     0, 1, 1, 0) \
    X(LEADERBOARD, 0, 0, 1, 0) \
    X(ONLINE,      0, 0, 1, 0) \
    X(HISTORY,     0, 0, 1, 0) \
    X(ROOM_CREATE,   1, 1, 1, 1) \
    X(ROOM_LIST,     0, 0, 1, 0) \
    X(ROOM_INFO,     0, 0, 1, 0) \
    X(ROOM_LEAVE,    0, 0, 1, 0) \
    X(JOIN_REQ,      1, 1, 1, 0) \
    X(JOIN_CANCEL,   0, 0, 1, 0) \
    X(JOIN_ACCEPT,   1, 1, 1, 0) \
    X(JOIN_REJECT,   1, 1, 1, 0) \
    X(INVITE,        1, 1, 1, 0) \
    X(INVITE_ACCEPT, 1, 1, 1, 0) \
    X(INVITE_REJECT, 1, 1, 1, 0) \
    X(KICK,          1, 1, 1, 0) \
    X(ROLESET,       2, 2, 1, 0) \
    X(START,         0, 0, 1, 0) \
    X(CHAT,          1, 1, 1, 1) \
    X(WOLF_VOTE,     1, 1, 1, 0) \
    X(WOLFSEER,      1, 1, 1, 0) \
    X(SEE,           1, 1, 1, 0) \
    X(GUARD,         1, 1, 1, 0) \
    X(WITCH_SAVE,    0, 0, 1, 0) \
    X(WITCH_POISON,  1, 1, 1, 0) \
    X(WITCH_SKIP,    0, 0, 1, 0) \
    X(NOMINATE,      1, 1, 1, 0) \
    X(NOMINATE_SKIP, 0, 0, 1, 0) \
    X(FINAL,         1, 1, 1, 0) \
    X(SHOOT,         1, 1, 1, 0) \
    X(QUIT_GAME,     0, 0, 1, 0)

typedef enum {
#define X(n, a, b, c, d) CMD_##n,
    PROTO_COMMANDS(X)
#undef X
    CMD__COUNT
} CmdId;

typedef struct { const char *name; int min_args; int max_args; int auth; int tail; } CmdInfo;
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

/* Ma loi phong (buoc 3) */
#define E_NOT_IN_ROOM       "NOT_IN_ROOM"
#define E_ALREADY_IN_ROOM   "ALREADY_IN_ROOM"
#define E_NO_SUCH_ROOM      "NO_SUCH_ROOM"
#define E_ROOM_FULL         "ROOM_FULL"
#define E_ROOM_PLAYING      "ROOM_PLAYING"
#define E_NOT_OWNER         "NOT_OWNER"
#define E_BAD_ROOM_NAME     "BAD_ROOM_NAME"
#define E_REQUEST_PENDING   "REQUEST_PENDING"
#define E_NO_REQUEST        "NO_REQUEST"
#define E_NO_INVITE         "NO_INVITE"
#define E_ALREADY_INVITED   "ALREADY_INVITED"
#define E_USER_OFFLINE      "USER_OFFLINE"
#define E_TARGET_IN_ROOM    "TARGET_IN_ROOM"
#define E_NOT_IN_THIS_ROOM  "NOT_IN_THIS_ROOM"
#define E_BAD_TARGET        "BAD_TARGET"
#define E_BAD_ROLE          "BAD_ROLE"
#define E_BAD_VALUE         "BAD_VALUE"

/* Su kien phong (EVT|<LOAI>|...) */
#define EV_JOIN_REQ         "JOIN_REQ"
#define EV_JOIN_REQ_END     "JOIN_REQ_END"
#define EV_JOIN_RESULT      "JOIN_RESULT"
#define EV_INVITED          "INVITED"
#define EV_INVITE_END       "INVITE_END"
#define EV_INVITE_RESULT    "INVITE_RESULT"
#define EV_ROOM_INFO        "ROOM_INFO"
#define EV_ROOM_JOIN        "ROOM_JOIN"
#define EV_ROOM_LEAVE       "ROOM_LEAVE"
#define EV_ROOM_OWNER       "ROOM_OWNER"
#define EV_ROLESET          "ROLESET"
#define EV_KICKED_FROM_ROOM "KICKED_FROM_ROOM"

/* Ly do / gia tri trong su kien phong */
#define RS_LEFT          "LEFT"
#define RS_KICKED        "KICKED"
#define RS_DISCONNECTED  "DISCONNECTED"
#define RS_CANCELLED     "CANCELLED"
#define RS_EXPIRED       "EXPIRED"
#define RS_REJECTED      "REJECTED"
#define RS_ACCEPTED      "ACCEPTED"
#define VAL_ON           "ON"
#define VAL_OFF          "OFF"

/* ---- Buoc 5: lenh trong van ---- */
/* Ma loi (dung lai E_BAD_TARGET, E_BAD_VALUE, E_NOT_IN_ROOM, E_INTERNAL) */
#define E_NOT_ENOUGH_PLAYERS "NOT_ENOUGH_PLAYERS"
#define E_PLAYER_OFFLINE     "PLAYER_OFFLINE"
#define E_NOT_IN_GAME        "NOT_IN_GAME"
#define E_DEAD               "DEAD"
#define E_WRONG_PHASE        "WRONG_PHASE"
#define E_WRONG_ROLE         "WRONG_ROLE"
#define E_ALREADY_ACTED      "ALREADY_ACTED"
#define E_NO_POTION          "NO_POTION"
#define E_NO_BITE            "NO_BITE"
#define E_WRONG_CHANNEL      "WRONG_CHANNEL"

/* Su kien van (EVT|<LOAI>|...) */
#define EV_GAME_START        "GAME_START"
#define EV_ROLE              "ROLE"
#define EV_PHASE             "PHASE"
#define EV_WOLF_VOTE         "WOLF_VOTE"
#define EV_WITCH_INFO        "WITCH_INFO"
#define EV_DEATH             "DEATH"
#define EV_NOMINATE_RESULT   "NOMINATE_RESULT"
#define EV_FINAL_RESULT      "FINAL_RESULT"
#define EV_HUNTER_TURN       "HUNTER_TURN"
#define EV_CHAT              "CHAT"
#define EV_GAME_END          "GAME_END"
#define EV_GAME_RESULT       "GAME_RESULT"

/* Gia tri trong thong diep van */
#define CAUSE_NIGHT          "NIGHT"       /* khong noi bi can hay bi doc */
#define CAUSE_HANGED         "HANGED"
#define CAUSE_SHOT           "SHOT"
#define CAUSE_QUIT           "QUIT"
#define CHAN_PUBLIC          "PUBLIC"
#define CHAN_WOLF            "WOLF"
#define CHAN_DEAD            "DEAD"
#define CHAN_ROOM            "ROOM"
#define WINNER_VILLAGE       "VILLAGE"
#define WINNER_WOLVES        "WOLVES"
#define WINNER_IDIOT         "IDIOT"
#define RESULT_WIN           "WIN"
#define RESULT_LOSE          "LOSE"
#define SEE_WOLF             "WOLF"        /* ket qua SEE */
#define SEE_NOT_WOLF         "NOT_WOLF"
#define WSEE_SEER            "SEER"        /* ket qua WOLFSEER */
#define WSEE_NOT_SEER        "NOT_SEER"
#define FINAL_HANG           "HANG"        /* tham so FINAL */
#define FINAL_SPARE          "SPARE"
#define VERDICT_HANGED       "HANGED"      /* FINAL_RESULT */
#define VERDICT_SPARED       "SPARED"

/* ---- Buoc 6: gui file log van, gioi han toc do ---- */
#define E_RATE_LIMIT         "RATE_LIMIT"
/* EVT|FILE_BEGIN|<ten>|<so byte>, dung <so byte> byte tho, EVT|FILE_END|<ten> */
#define EV_FILE_BEGIN        "FILE_BEGIN"
#define EV_FILE_END          "FILE_END"

/* ---- Buoc 7: giu cho khi mat ket noi ---- */
#define EV_PLAYER_DC         "PLAYER_DC"   /* EVT|PLAYER_DC|<u>: mat ket noi, con giu cho */
#define EV_PLAYER_BACK       "PLAYER_BACK" /* EVT|PLAYER_BACK|<u>: da ket noi lai */
/* Khoi RESYNC cho phien moi: RESYNC, ROLE, RESYNC_INFO..., [POTIONS], WOLF_VOTE..., PHASE */
#define EV_RESYNC            "RESYNC"      /* |<van>|<n>|<tam diem/->|<u>:<ALIVE/DEAD>:<vai/->:<ON/OFF>,... */
#define EV_RESYNC_INFO       "RESYNC_INFO" /* |<dem>|<dong rieng cu, bo tien to OK| hoac EVT|> */
#define EV_POTIONS           "POTIONS"     /* |<cuu 0/1>|<doc 0/1> */
#define VAL_ALIVE            "ALIVE"
#define VAL_DEAD             "DEAD"

/* ---- Vai dac biet (chu phong bat/tat) ---- */
#define ROLE_SPECIALS(X) \
    X(WOLFSEER) X(SEER) X(GUARD) X(WITCH) X(HUNTER) X(ELDER) X(IDIOT)

typedef enum {
#define X(n) ROLE_##n,
    ROLE_SPECIALS(X)
#undef X
    ROLE__COUNT
} SpecialRole;

/* Ten chu hoa, NULL neu ngoai khoang. */
const char *proto_role_name(SpecialRole r);
/* Khong phan biet hoa thuong; -1 neu khong co. */
int proto_find_role(const char *s);

/* Hai vai luon co */
#define ROLE_NAME_WOLF      "WOLF"
#define ROLE_NAME_VILLAGER  "VILLAGER"

/* ---- Cac pha cua van (muc 6.2) ---- */
#define GAME_PHASES(X) \
    X(ROLE_REVEAL) X(NIGHT) X(WITCH) X(DAY_ANNOUNCE) X(HUNTER) \
    X(DISCUSS) X(NOMINATE) X(DEFENSE) X(FINAL_VOTE) X(ENDED)

typedef enum {
#define X(n) PHASE_##n,
    GAME_PHASES(X)
#undef X
    PHASE__COUNT
} GamePhase;

/* Ten chu hoa, NULL neu ngoai khoang. */
const char *proto_phase_name(GamePhase p);

#endif
