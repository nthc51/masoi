/* Phan phoi 1 dong lenh toi handler cua tung module. */
#ifndef WW_DISPATCH_H
#define WW_DISPATCH_H

void dispatch_line(int cid, char *line);    /* dung lam net_line_fn */
void dispatch_too_long(int cid);            /* dung lam net_toolong_fn */

#endif
