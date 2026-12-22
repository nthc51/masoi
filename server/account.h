/* Kho tai khoan thuan (khong socket, khong log): bang trong bo nho + file. */
#ifndef WW_ACCOUNT_H
#define WW_ACCOUNT_H

#include "../common/config.h"

typedef struct {
    char      name[USERNAME_MAX + 1];
    char      hash[128];                 /* "$6$<salt>$<86 ky tu>" ~ 106 byte */
    int       score, wins, losses, games;
    long long created;                   /* unix time */
    int       fails;                     /* so lan sai lien tiep (chi trong bo nho) */
    long long lock_until_ms;             /* 0 = khong khoa */
} Account;

typedef enum { ACC_OK, ACC_BAD_USERNAME, ACC_BAD_PASSWORD, ACC_EXISTS,
               ACC_FAILED, ACC_LOCKED, ACC_WRONG_OLD, ACC_IO } AccResult;

/* Nap file. Tra so tai khoan nap duoc; file khong ton tai (ENOENT) -> 0, bang rong.
 * Loi mo file khac (EACCES...) -> -1, bang rong va moi lan ghi (register/chpass)
 * tra ACC_IO de khong ghi de file; nguoi goi nen tu choi khoi dong.
 * Dong hong -> bo qua, dem vao *bad. */
int  acc_init(const char *path, long long lock_ms, int *bad);
void acc_free(void);
int  acc_valid_username(const char *u);   /* 1/0 */
int  acc_valid_password(const char *p);   /* 1/0 */
int  acc_find(const char *u);             /* chi so, khong phan biet hoa thuong; -1 */
const Account *acc_get(int idx);          /* NULL neu ngoai khoang; khong giu lau (realloc) */
int  acc_count(void);
AccResult acc_register(const char *u, const char *p, long long now_unix);
/* *idx = chi so khi ACC_OK; *wait_ms = thoi gian con khoa khi ACC_LOCKED. */
AccResult acc_login(const char *u, const char *p, long long now_ms, int *idx, long long *wait_ms);
AccResult acc_chpass(int idx, const char *old_p, const char *new_p);
/* Ket qua 1 van: score = new_score[i], wins/losses theo won[i], games + 1, ghi file
 * 1 lan. Ten khong co -> bo qua. Loi ghi -> ACC_IO (bo nho van doi). */
AccResult acc_record_results(const char *const names[], const int won[],
                             const int new_score[], int n);
/* Chi so cac tai khoan, sap: score giam, wins giam, ten tang (khong phan biet hoa thuong). */
int  acc_top(int *out, int max);

#endif
