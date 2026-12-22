/* Nhan file tu server theo so byte (dac ta muc 4):
 * EVT|FILE_BEGIN|<ten>|<so byte>, dung <so byte> byte tho, EVT|FILE_END|<ten>.
 * File ghi ra downloads/<ten>.part.<pid>, chi rename khi thay FILE_END dung. */
#ifndef WW_CLIENT_FILERECV_H
#define WW_CLIENT_FILERECV_H

#include <stddef.h>
#include <stdio.h>

#define FILE_RECV_MAX  (16UL * 1024 * 1024)  /* byte, toi da 1 file */
#define FILE_NAME_MAX  64

typedef struct {
    int    active;                  /* giua FILE_BEGIN va FILE_END */
    size_t size;
    size_t left;                    /* byte tho con phai doc */
    FILE  *fp;                      /* NULL: doc bo (co loi) */
    char   name[FILE_NAME_MAX + 1]; /* "" neu ten xau */
    char   part[128];               /* duong dan file tam */
    char   err[96];                 /* ly do loi, "" neu chua loi */
} FileRecv;

void   fr_init(FileRecv *r);
/* 1: dong FILE_BEGIN hop le, chuyen sang che do byte (ten xau hay khong mo
 * duoc file thi van doc bo du so byte, loi bao o fr_end).
 * 0: khong phai FILE_BEGIN. -1: FILE_BEGIN sai dinh dang (msg), phai ngat. */
int    fr_begin(FileRecv *r, const char *line, char *msg, size_t cap);
size_t fr_want(const FileRecv *r);      /* 0 = che do dong */
size_t fr_feed(FileRecv *r, const char *d, size_t n); /* tra so byte da dung */
/* Dong dau tien sau cac byte tho.
 * 1: la FILE_END; msg = da luu / loi.  0: khong co file nao dang cho.
 * -1: dang cho FILE_END ma gap dong khac -> lech luong, phai ngat (msg). */
int    fr_end(FileRecv *r, const char *line, char *msg, size_t cap);
void   fr_abort(FileRecv *r);           /* mat ket noi / thoat: xoa .part */

#endif
