/* Theo doi van tu cac dong server gui: pha, han, vai, song/chet.
 * Chi de hien thi va dem nguoc, khong kiem tra luat choi. */
#ifndef WW_CLIENT_GAME_VIEW_H
#define WW_CLIENT_GAME_VIEW_H

#include <stddef.h>

#include "../common/config.h"

#define GV_PHASE_MAX 16
#define GV_ROLE_MAX  16
#define GV_MATES_MAX (MAX_PLAYERS * (USERNAME_MAX + 1))

typedef struct {
    char      phase[GV_PHASE_MAX];   /* "" = khong co pha */
    int       day;
    long long deadline_ms;           /* dong ho don dieu */
    char      role[GV_ROLE_MAX];     /* "" = chua biet */
    char      mates[GV_MATES_MAX];   /* dong doi Soi, "" = khong co */
    int       n;                     /* so nguoi choi da biet */
    char      name[MAX_PLAYERS][USERNAME_MAX + 1];
    int       dead[MAX_PLAYERS];
    int       off[MAX_PLAYERS];      /* 1 = dang mat ket noi */
    char      focus[USERNAME_MAX + 1]; /* nguoi tren gian, "" = khong co */
    unsigned  reminded;              /* bit i = moc nhac thu i da xong */
} GameView;

void gv_init(GameView *v);
/* Cap nhat tu EVT|GAME_START/ROLE/PHASE/DEATH/PLAYER_DC/PLAYER_BACK/GAME_END;
 * NOMINATE_RESULT va tam diem cua RESYNC dat focus; RESYNC nap lai tu dau;
 * quen van khi OK|QUIT_GAME, OK|ROOM_LEAVE, OK|LOGOUT. Dong khac: bo qua. */
void gv_feed(GameView *v, const char *line, long long now_ms);
/* Chuoi cho /status. Tra 1 neu dang trong van, 0 neu khong. */
int  gv_status(const GameView *v, long long now_ms, char *out, size_t outsz);
/* 1 + chuoi nhac khi vua qua moc 30/10/5 s. */
int  gv_tick(GameView *v, long long now_ms, char *out, size_t outsz);
/* So ms toi moc nhac tiep theo; -1 neu khong con moc. */
int  gv_poll_timeout(const GameView *v, long long now_ms);
/* Ten pha hien tai hoac "". */
const char *gv_phase(const GameView *v);

#endif
