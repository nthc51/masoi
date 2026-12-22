/* Handler lenh tai khoan: noi account.c (thuan) + session.c + net.c.
 * f[0] = ten lenh, f[1..nf-1] = tham so (dispatch da kiem tra so truong). */
#ifndef WW_ACCOUNT_CMD_H
#define WW_ACCOUNT_CMD_H

void cmd_register(int cid, char **f, int nf);
void cmd_login(int cid, char **f, int nf);
void cmd_logout(int cid, char **f, int nf);
void cmd_chpass(int cid, char **f, int nf);
void cmd_profile(int cid, char **f, int nf);
void cmd_leaderboard(int cid, char **f, int nf);
void cmd_online(int cid, char **f, int nf);
void cmd_history(int cid, char **f, int nf);

#endif
