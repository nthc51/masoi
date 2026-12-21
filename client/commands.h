/* Doi dong nguoi dung go thanh dong giao thuc. Khong kiem tra luat choi. */
#ifndef WW_CLIENT_COMMANDS_H
#define WW_CLIENT_COMMANDS_H

#include <stddef.h>

typedef enum { CL_SEND, CL_QUIT, CL_LOCAL_ERR, CL_NONE } ClAction;

/* CL_SEND: out = dong giao thuc (khong co '\n').
 * CL_LOCAL_ERR / CL_NONE: out = thong bao cho nguoi dung (co the rong).
 * CL_QUIT: out = "". out luon ket thuc bang '\0' neu outsz > 0. */
ClAction cmd_translate(const char *input, char *out, size_t outsz);

#endif
