/* Noi dung log van (muc 8): doi trang thai Game / GameReport thanh dong log.
 * Khong gui gi qua mang; file mo loi (fp NULL) thi moi ham bo qua. */
#ifndef WW_FLOW_LOG_H
#define WW_FLOW_LOG_H

#include "game.h"
#include "gamelog.h"

/* Dau file. peers[i] = "ip:port" cua nguoi choi i luc bat dau (NULL -> "-"). */
void flow_log_start(GameLog *gl, const Game *g, int room_id, const int roles_on[ROLE__COUNT],
                    const char *const peers[]);
/* Sau 1 lan game_advance: ket qua pha cu -> nguoi chet -> tieu de pha moi.
 * nominee = nguoi tren gian truoc khi advance. */
void flow_log_step(GameLog *gl, const Game *g, const GameReport *rep, int nominee);
/* Sau game_quit cua nguoi idx. */
void flow_log_quit(GameLog *gl, const Game *g, int idx, const GameReport *rep);
void flow_log_end(GameLog *gl, const Game *g, const char *winner, const int won[],
                  const int olds[], const int news[]);

#endif
