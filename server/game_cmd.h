/* Handler lenh trong van (giong room_cmd.c): user luon lay tu phien.
 * f[0] = ten lenh, f[1..nf-1] = tham so (dispatch da kiem tra so truong). */
#ifndef WW_GAME_CMD_H
#define WW_GAME_CMD_H

#include "../common/protocol.h"

/* Tru 1 token cua tai khoan; het thi gui ERR|<CMD>|RATE_LIMIT, tra 1. */
int  cmd_rate_limited(int cid, CmdId id);
void cmd_start(int cid, char **f, int nf);
void cmd_quit_game(int cid, char **f, int nf);
void cmd_chat(int cid, char **f, int nf);
void cmd_wolf_vote(int cid, char **f, int nf);
void cmd_wolfseer(int cid, char **f, int nf);
void cmd_see(int cid, char **f, int nf);
void cmd_guard(int cid, char **f, int nf);
void cmd_witch_save(int cid, char **f, int nf);
void cmd_witch_poison(int cid, char **f, int nf);
void cmd_witch_skip(int cid, char **f, int nf);
void cmd_nominate(int cid, char **f, int nf);
void cmd_nominate_skip(int cid, char **f, int nf);
void cmd_final(int cid, char **f, int nf);
void cmd_shoot(int cid, char **f, int nf);

#endif
