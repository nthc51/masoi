/* Handler lenh trong van (giong room_cmd.c): user luon lay tu phien.
 * f[0] = ten lenh, f[1..nf-1] = tham so (dispatch da kiem tra so truong). */
#ifndef WW_GAME_CMD_H
#define WW_GAME_CMD_H

void cmd_start(int cid, char **f, int nf);
void cmd_quit_game(int cid, char **f, int nf);

#endif
