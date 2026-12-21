/* Phong choi thuan (khong socket, khong dong ho): bang phong trong bo nho.
 * Bao ra ngoai qua 2 hook notify/log; hook NULL thi bo qua. */
#ifndef WW_ROOM_H
#define WW_ROOM_H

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
void room_set_state(int id, RoomState s);

#endif
