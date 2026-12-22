/* Luong van theo phong: noi game.c (luat thuan) voi timer.c + net.c.
 * Moi phong PLAYING co 1 van va 1 hen gio pha. Trang thai van chi nam o day. */
#ifndef WW_GAME_FLOW_H
#define WW_GAME_FLOW_H

#include <stdint.h>

#include "game.h"

void flow_init(void);
/* Tat server: goi TRUOC net_shutdown/room_free/timer_free. Van dang chay bi huy
 * (khong diem, khong DEATH); van da ENDED dang cho ket thuc thi hoan tat. */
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
/* Mat ket noi giua van: giu cho T_RECONNECT giay, bao PLAYER_DC (muon hon neu rot
 * qua nhieu lan: DC_NOTICE_*). 1: da giu cho (nguoi goi KHONG roi phong);
 * 0: khong o van, hoac khong dat duoc hen gio (coi nhu roi van). */
int  flow_hold(const char *user);
/* Phien moi cua nguoi trong van: huy han giu cho, bao PLAYER_BACK cho nguoi khac
 * (neu ho da nhan PLAYER_DC). Khong lam gi neu khong dang giu cho (vd tiep quan). */
void flow_back(const char *user);
/* Gui khoi RESYNC (trang thai van) cho phien hien tai cua user; khong o van: khong lam gi. */
void flow_resync(const char *user);
/* Van user dang choi (ke ca da chet, chua roi van); NULL neu khong. */
Game *flow_game_of(const char *user, int *room_id);
/* Sau moi hanh dong: pha xong som -> game_advance, lap toi khi chua xong hoac ENDED. */
void flow_after_action(int room_id);
/* Moi nguoi choi con trong phong (chua roi van, con la thanh vien phong). */
void flow_send_players(int room_id, const char *line);
/* Rieng nguoi choi idx (neu con trong phong); keep = 1: luu lai cho RESYNC. */
void flow_send_private(int room_id, int idx, const char *line, int keep);
/* 1 dong hanh dong vao log van. Goi ngay khi hanh dong duoc nhan, truoc moi lan gui
 * va truoc flow_after_action, de dung truoc dong ket qua pha. */
void flow_note(int room_id, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void flow_note_vote(int room_id, const char *fmt, ...)      /* phieu can: co tran */
    __attribute__((format(printf, 2, 3)));
/* Nho phieu can moi cua Soi idx; 0 neu trung muc tieu cu trong dem nay (khong can ghi). */
int  flow_vote_changed(int room_id, int idx, int target);

#endif
