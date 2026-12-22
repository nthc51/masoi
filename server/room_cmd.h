/* Handler lenh phong: noi room.c (thuan) + session.c + net.c.
 * f[0] = ten lenh, f[1..nf-1] = tham so (dispatch da kiem tra so truong). */
#ifndef WW_ROOM_CMD_H
#define WW_ROOM_CMD_H

void room_cmd_init(void);   /* room_init + gan hook phien; goi sau session_init() */
void cmd_room_create(int cid, char **f, int nf);
void cmd_room_list(int cid, char **f, int nf);
void cmd_room_info(int cid, char **f, int nf);
void cmd_room_leave(int cid, char **f, int nf);
void cmd_roleset(int cid, char **f, int nf);
void cmd_join_req(int cid, char **f, int nf);
void cmd_join_cancel(int cid, char **f, int nf);
void cmd_join_accept(int cid, char **f, int nf);
void cmd_join_reject(int cid, char **f, int nf);
void cmd_invite(int cid, char **f, int nf);
void cmd_invite_accept(int cid, char **f, int nf);
void cmd_invite_reject(int cid, char **f, int nf);
void cmd_kick(int cid, char **f, int nf);

/* Dat lai (dung 1) hen gio het han yeu cau/loi moi theo room_next_deadline(). */
void room_cmd_rearm(void);

#endif
