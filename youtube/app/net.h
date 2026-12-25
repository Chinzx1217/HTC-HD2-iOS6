/* net: plain http for the online source, own code on BSD sockets. No cookies, no login; the program names itself honestly.
 * tests/net_test.c runs the same file on the PC. */
#ifndef NET_H
#define NET_H
#include "tube.h"

/* GET; follows redirects on http. The answer (0-terminated) goes to *DATA, free() it. Gives the status, or < 0: -1 no connection, -2 no answer in time, -3 broken.
 * WHERE (may be NULL, 600 bytes) gets the last address. With HEAD_ONLY the first answer counts, a redirect is not followed but its goal is written to WHERE. */
int net_get(const char *url, int seconds, int max, char **data, int *bytes, char *where, int head_only);

/* A film that is read ahead into memory by a thread of its own; several readers share it. */
typedef struct net_film net_film;
typedef struct {
	int64_t size, from, to;                         /* bytes of the file; what is in memory now */
	double rate;                                    /* bytes/s of the last seconds */
	int full, broken, drops;                        /* everything that fits or exists is there; given up; connections lost */
} net_state;
net_film *net_open(const char *url, int *status);   /* blocks until the size is known; NULL: *status as net_get */
tube_source net_source(net_film *f, int need);      /* one reader; NEED = bytes in hand before playing goes on */
void net_look(net_film *f, net_state *s);
void net_stop(net_film *f);                         /* nobody wants it any more: readers that wait give up now */
void net_release(net_film *f);                      /* the opener's own hold; the readers have theirs */

/* The feeds of the old YouTube programs */
typedef struct { char id[16], title[400], who[120], about[2000], day[12], owner[40]; double length; int64_t views; } net_entry;
int net_entries(const char *xml, net_entry *to, int max, int comments);      /* comments: entries without a film are taken, too */
#endif
