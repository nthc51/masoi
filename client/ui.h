/* Hien thi tren terminal, to mau bang ma ANSI. */
#ifndef WW_CLIENT_UI_H
#define WW_CLIENT_UI_H

/* In 1 dong tu server: OK xanh la, ERR do, EVT vang, con lai binh thuong.
 * Ky tu dieu khien trong dong bi thay bang '?' (chong chen ma ANSI). */
void ui_show_line(const char *line);

/* Thong bao cua chinh client (mau xanh lam). */
void ui_info(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

#endif
