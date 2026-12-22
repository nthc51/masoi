/* Luong van theo phong: noi game.c (luat thuan) voi timer.c + net.c.
 * Moi phong PLAYING co 1 van va 1 hen gio pha. Trang thai van chi nam o day. */
#ifndef WW_GAME_FLOW_H
#define WW_GAME_FLOW_H

#include <stdint.h>

#include "game.h"

void flow_init(void);
void flow_free(void);
/* Chia vai, phong -> PLAYING, gui GAME_START/ROLE/PHASE. 0 ok; -1 het cho/loi
 * (khi -1 thi chua doi gi). */
int  flow_start(int room_id, uint64_t seed);
int  flow_room_playing(int room_id);               /* 1 neu phong co van dang chay */
/* Nguoi choi roi van: chet QUIT, xet thang thua; KHONG roi phong (nguoi goi tu
 * room_leave/room_user_gone ngay sau). Tu luc nay user khong nhan tin cua van.
 * Neu van ket thuc vi lan roi nay, phan ket thuc (PHASE ENDED, GAME_END, diem,
 * ROOM_INFO) chay o luot timer_run ke tiep, tuc la sau khi user da ra khoi phong. */
void flow_quit(const char *user);
/* Van user dang choi (ke ca da chet, chua roi van); NULL neu khong. */
Game *flow_game_of(const char *user, int *room_id);
/* Sau moi hanh dong: pha xong som -> game_advance, lap toi khi chua xong hoac ENDED. */
void flow_after_action(int room_id);
/* Moi nguoi choi con trong phong (chua roi van, con la thanh vien phong). */
void flow_send_players(int room_id, const char *line);
/* Rieng nguoi choi idx (neu con trong phong); keep = 1: luu lai cho RESYNC (Buoc 7). */
void flow_send_private(int room_id, int idx, const char *line, int keep);

#endif
