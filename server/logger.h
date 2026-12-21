/* Log hoat dong server: logs/server.log, moi dong mot su kien. */
#ifndef WW_LOGGER_H
#define WW_LOGGER_H

int  log_open(const char *path);          /* mo che do "a"; -1 neu loi. Chua mo/loi -> log_event ghi ra stderr */
void log_close(void);
/* peer/user NULL -> "-". Ghi "[ts] [peer] [user] ACTION detail\n" va fflush.
 * Ky tu dieu khien trong detail doi thanh '?'. */
void log_event(const char *peer, const char *user, const char *action,
               const char *fmt, ...) __attribute__((format(printf, 4, 5)));

#endif
