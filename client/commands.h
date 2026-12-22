/* Doi dong nguoi dung go thanh dong giao thuc. Khong kiem tra luat choi. */
#ifndef WW_CLIENT_COMMANDS_H
#define WW_CLIENT_COMMANDS_H

#include <stddef.h>

typedef enum { CL_SEND, CL_QUIT, CL_LOCAL_ERR, CL_NONE, CL_STATUS } ClAction;

/* CL_SEND: out = dong giao thuc (khong co '\n').
 * CL_LOCAL_ERR / CL_NONE: out = thong bao cho nguoi dung (co the rong).
 * CL_QUIT / CL_STATUS: out = "". out luon ket thuc bang '\0' neu outsz > 0.
 * phase = ten pha hien tai ("" hoac NULL neu khong co), chi de dich /vote, /skip. */
ClAction cmd_translate(const char *input, const char *phase, char *out, size_t outsz);

#endif
