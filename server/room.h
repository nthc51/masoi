/* Phong choi thuan (khong socket, khong dong ho): bang phong trong bo nho.
 * Bao ra ngoai qua 2 hook notify/log; hook NULL thi bo qua. */
#ifndef WW_ROOM_H
#define WW_ROOM_H

#include <stddef.h>

#include "../common/config.h"
#include "../common/protocol.h"

typedef enum { RM_OK, RM_NOT_IN_ROOM, RM_ALREADY_IN_ROOM, RM_NO_SUCH_ROOM, RM_FULL,
               RM_PLAYING, RM_NOT_OWNER, RM_BAD_NAME, RM_REQ_PENDING, RM_NO_REQUEST,
               RM_NO_INVITE, RM_ALREADY_INVITED, RM_TARGET_IN_ROOM, RM_NOT_MEMBER,
               RM_BAD_TARGET, RM_BAD_ROLE, RM_INTERNAL } RoomErr;

/* Ma loi giao thuc, vd "NOT_OWNER". */
const char *room_err_code(RoomErr e);

typedef enum { ROOM_WAITING, ROOM_PLAYING } RoomState;

typedef struct {
    int       id;
    char      name[ROOM_NAME_MAX + 1];
    RoomState state;
    int       n;
    char      members[MAX_PLAYERS][USERNAME_MAX + 1];   /* members[0] = chu phong */
    int       roles[ROLE__COUNT];                       /* 1 = bat */
} Room;

/* Hop dong hook: chi duoc goi SAU khi trang thai room.c da nhat quan, theo dung thu tu
 * sinh ra. Hook co the goi bat ky ham room_* nao (thong bao moi duoc giao tiep sau do,
 * khong giao long nhau). */
typedef void (*room_notify_fn)(const char *user, const char *line);
typedef void (*room_log_fn)(const char *user, const char *action, const char *detail);

/* expire_ms = thoi han yeu cau / loi moi (dung o task sau). */
void room_init(room_notify_fn notify, room_log_fn log, long long expire_ms);
void room_free(void);

/* Id phong dang o; 0 neu khong. HAM DUY NHAT kiem tra luat "1 nguoi 1 phong". */
int  room_of(const char *user);
const Room *room_get(int id);                 /* NULL neu khong co */
int  room_list(int *ids, int max);            /* id tang dan; tra so phong ghi duoc */

RoomErr room_create(const char *user, const char *name, int *id);
RoomErr room_leave(const char *user);         /* ly do LEFT */
RoomErr room_set_role(const char *user, const char *role, int on);
/* ROOM_PLAYING: huy moi yeu cau xin vao / loi moi cua phong (CANCELLED). */
void room_set_state(int id, RoomState s);

/* now = ms don dieu; han = now + expire_ms cua room_init. Doi tuong so khong phan biet hoa thuong. */
RoomErr room_join_req(const char *user, int id, long long now);
RoomErr room_join_cancel(const char *user);
RoomErr room_join_accept(const char *owner, const char *target);
RoomErr room_join_reject(const char *owner, const char *target);
RoomErr room_invite(const char *owner, const char *target, long long now);
RoomErr room_invite_accept(const char *user, int id);
RoomErr room_invite_reject(const char *user, int id);
RoomErr room_kick(const char *owner, const char *target);
/* Kiem tra user la chu phong WAITING (NOT_IN_ROOM/NOT_OWNER+ACCESS_DENIED/ROOM_PLAYING); cmd chi de log. */
RoomErr room_owner_check(const char *user, const char *cmd);

/* LOGOUT, mat ket noi ngoai van, het han giu cho, van ket thuc khi dang mat ket noi (rot
 * giua van thi khong goi): roi phong (DISCONNECTED), huy yeu cau va loi moi cua user. */
void room_user_gone(const char *user);
/* Phien moi (tiep quan hoac ket noi lai): gui lai ROOM_INFO, JOIN_REQ (neu chu), INVITED. */
void room_resend(const char *user);

long long room_next_deadline(void);           /* han som nhat; -1 neu khong co */
void room_expire(long long now);              /* xu ly moi muc co han <= now */

/* "<prefix>|ROOM_INFO|id|ten|chu|trang thai|k/12|u1,u2|VAI1,VAI2"; -1 neu khong co/cat cut. */
int room_info_line(int id, const char *prefix, char *out, size_t outsz);

#endif
