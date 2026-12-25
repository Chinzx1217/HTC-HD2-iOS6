/* leo-xtra: when to fetch the orbit data and what counts as such a file. No system calls here, so it is tested on a PC. */
#ifndef LEO_XTRA_H
#define LEO_XTRA_H
#include "leo_gps.h"
typedef unsigned int u32;
enum { XTRA_CLOCK_MIN = 1796083200,             /* 1 December 2026: before that the clock was never set */
	XTRA_FRESH = 24 * 3600,                  /* a stored file older than this is fetched anew when GPS is used (our choice) */
	XTRA_USABLE = 7 * 86400,                 /* older than this it is not given to the receiver any more (our choice) */
	XTRA_AWAY = 2 * 86400,                   /* a fetched file has to be made at most so far from now */
	XTRA_AFTER_GOOD = 6 * 3600, XTRA_AFTER_BAD = 600, XTRA_AFTER_MANY = 3600, XTRA_MANY = 3,
	XTRA_ANSWER_MAX = LEO_XTRA_MAX + 4096 };

struct xtra_ops {
	int (*state)(struct leo_xtra_state *);                  /* 0 = kernel answers */
	u32 (*clock)(void), (*uptime)(void);
	int (*wifi)(void);                                      /* joined and with a name */
	u32 (*load)(unsigned char *, u32);                      /* bytes, 0 = none */
	int (*store)(const unsigned char *, u32);
	u32 (*fetch)(unsigned server, unsigned char *, u32);    /* bytes of the whole answer */
	int (*give)(const unsigned char *, u32);
};
struct xtra { int loaded; u32 made, next, failed; unsigned server; };
enum { XTRA_END = 1, XTRA_GAVE_STORED = 2, XTRA_GAVE_NEW = 4, XTRA_FAILED = 8 };
int xtra_step(struct xtra *x, const struct xtra_ops *op, unsigned servers);
/* The file inside an answer: where it starts, 0 = not a good answer. */
u32 xtra_body(const unsigned char *answer, u32 n, u32 *size);
#endif
