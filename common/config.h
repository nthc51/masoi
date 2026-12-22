/* Hang so cau hinh (dac ta muc 2). Thoi gian tinh bang giay,
 * se nhan voi WW_TIME_SCALE khi chay (buoc 5). */
#ifndef WW_CONFIG_H
#define WW_CONFIG_H

/* Mang */
#define PORT          5500
#define MAX_CLIENTS   200
#define MAX_LINE      2048          /* byte, khong tinh '\n' */
#define OUTQ_LIMIT    (256 * 1024)  /* hang doi ra 1 client; vuot -> ngat */
#define READ_BUDGET   (64 * 1024)   /* doc toi da / ket noi / vong poll */

/* Phat hien rot mang khong co FIN, khoang 30 giay (giay that, khong nhan scale) */
#define KEEPALIVE_IDLE    15
#define KEEPALIVE_INTVL   5
#define KEEPALIVE_CNT     3
#define KEEPALIVE_USER_MS 30000     /* TCP_USER_TIMEOUT: du lieu gui di chua duoc xac nhan */

/* Bao rot mang (PLAYER_DC) cua moi ghe: bao lien toi da BURST lan, roi moi SEC giay that 1 lan */
#define DC_NOTICE_BURST   5
#define DC_NOTICE_SEC     5

/* Van choi */
#define MIN_PLAYERS   5
#define MAX_PLAYERS   12
#define ROOM_NAME_MAX 32            /* byte, ten phong */

/* Diem xep hang */
#define SCORE_WIN     3
#define SCORE_LOSS    1             /* tru khi thua, diem khong xuong duoi 0 */

/* Thoi gian (giay) */
#define T_ROLE_REVEAL    10
#define T_NIGHT          60
#define T_WITCH          20
#define T_DAY_ANNOUNCE   5
#define T_DISCUSS        120
#define T_NOMINATE       30
#define T_DEFENSE        30
#define T_FINAL_VOTE     20
#define T_HUNTER         20
#define T_RECONNECT      90
#define T_INVITE_EXPIRE  60

/* Tai khoan */
#define USERNAME_MIN      3
#define USERNAME_MAX      20
#define PASSWORD_MIN      6
#define PASSWORD_MAX      64
#define LOGIN_MAX_FAILS   5
#define T_LOGIN_LOCK      60            /* giay, nhan WW_TIME_SCALE */
#define LEADERBOARD_SIZE  10

/* Duong dan (tuong doi theo thu muc chay server) */
#define DATA_DIR      "data"
#define ACCOUNTS_FILE "data/accounts.txt"
#define LOG_DIR       "logs"
#define SERVER_LOG    "logs/server.log"
#define GAMES_DIR     "logs/games"
#define GAMES_INDEX   "logs/games/index.txt"
#define DOWNLOAD_DIR  "downloads"      /* client luu file nhan duoc */

/* Log van va lich su */
#define GAMELOG_VOTE_MAX (64 * 1024)   /* log qua muc nay thi thoi ghi phieu can, rot/vao lai */
#define GAMELOG_SEND_MAX (OUTQ_LIMIT - 64 * 1024)   /* lon hon thi khong gui: chua cho cho ket qua */
#define HISTORY_SIZE     10
#define HISTORY_TAIL     (256 * 1024)  /* chi doc phan cuoi index */

/* Gioi han toc do CHAT / WOLF_VOTE / HISTORY moi tai khoan (giay that) */
#define RATE_BURST    10
#define RATE_PER_SEC  5

#endif
