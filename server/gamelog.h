/* File log tung van va chi muc lich su (dac ta muc 8). Chi lo file:
 * khong biet socket hay luat choi. Loi tra ve -1, noi goi tu ghi server.log. */
#ifndef WW_GAMELOG_H
#define WW_GAMELOG_H

#include <stddef.h>
#include <stdio.h>

typedef struct {
    FILE  *fp;          /* NULL: khong mo duoc, cac ham ghi bo qua */
    int    id;
    size_t bytes;       /* so byte da ghi */
    int    votes_cut;   /* da ghi dong bao luoc bo */
} GameLog;

/* Tao GAMES_DIR, quet ma lon nhat; -1 neu khong tao duoc thu muc. */
int  gamelog_init(void);
/* Cap ma moi vao gl->id (luon > 0) va tao file moi (khong ghi de).
 * -1: khong mo duoc (gl->fp NULL, gl->id van hop le). */
int  gamelog_open(GameLog *gl);
/* Moi lan goi ghi 1 dong va fflush; ky tu dieu khien thanh '?'. */
void gamelog_raw(GameLog *gl, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));          /* khong co gio */
void gamelog_line(GameLog *gl, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));          /* "[HH:MM:SS] ..." */
/* Nhu gamelog_line, bo qua khi log da >= GAMELOG_VOTE_MAX. Dung cho dong ma nguoi
 * choi co the sinh ra khong gioi han: phieu can, mat ket noi / ket noi lai. */
void gamelog_vote(GameLog *gl, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));
/* 0 ok; -1 neu co loi ghi. Goi lai vo hai. */
int  gamelog_close(GameLog *gl);

void gamelog_name(int id, char *out, size_t cap);   /* "game_7.log" */
/* Doc ca file vao bo nho cap phat (nguoi goi free). -1 neu loi (*data NULL). */
int  gamelog_load(int id, char **data, size_t *len);

typedef struct { const char *name, *role; int won, delta; } GameHistRow;
/* Them 1 dong "id|end_unix|winner|u:VAI:WIN:+3,..." vao GAMES_INDEX; -1 neu loi. */
int  gamelog_index_add(int id, const char *winner, const GameHistRow rows[], int n);
/* Ghi vao out "<id>:<end>:<winner>:<vai>:<WIN/LOSE>:<diem>,..." cua user (moi
 * nhat truoc, toi da HISTORY_SIZE, chi muc nguyen ven); tra so van. */
int  gamelog_history(const char *user, char *out, size_t cap);

#endif
