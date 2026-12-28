#ifndef LEO_CELL_BRAIN_H
#define LEO_CELL_BRAIN_H
#include "leo_cell_abi.h"

/* what the user wants: the page's preferences file, the password (memory only), Apple's airplane switch */
struct leo_cell_want {
	int data, roaming, plane;
	char apn[LEO_CELL_APN_MAX], user[LEO_CELL_LOGIN_MAX], password[LEO_CELL_LOGIN_MAX];
};
struct leo_cell_ops {
	int (*set)(const struct leo_cell_set *);              /* 0 = the kernel took it */
	int (*up)(const struct leo_cell_state *);             /* address, route, DNS; 0 = done */
	void (*down)(void);
	void (*keep)(const struct leo_cell_state *);          /* now and then while it is up: is all still there? */
};
struct leo_cell_brain {
	int begun, planed, on_wifi, every, configured;
	unsigned with, without, patience, rest, since, count;
	char apn[LEO_CELL_APN_MAX], user[LEO_CELL_LOGIN_MAX], password[LEO_CELL_LOGIN_MAX];  /* as the kernel has them */
};
/* Wi-Fi comes back some time after a start of the phone; a moment without it, or a moment with it, changes nothing */
enum { LEO_CELL_BOOT = 45, LEO_CELL_GONE = 5, LEO_CELL_SURE = 10, LEO_CELL_REST = 10, LEO_CELL_KEEP = 5, LEO_CELL_OFTEN = 30, LEO_CELL_SELDOM = 60 };
/* once a second */
void leo_cell_step(struct leo_cell_brain *, const struct leo_cell_state *, const struct leo_cell_want *, int wifi, const struct leo_cell_ops *);

/* The counter. The kernel counts since the start of the phone, the file keeps the sum. */
struct leo_cell_used { long long before, now; int reset; };   /* total = before + the kernel's count, in KB; now = that count when it was written */
/* both: 1 = to be written */
int leo_cell_used_start(struct leo_cell_used *, long long kernel);
int leo_cell_used_step(struct leo_cell_used *, long long kernel, int reset, int up);
enum { LEO_CELL_WRITE = 600, LEO_CELL_WORTH = 1024 };
/* bits of the notify state org.htcleo.cell, for the page */
enum { LEO_CELL_SAYS_READY = 1, LEO_CELL_SAYS_PASSWORD = 2, LEO_CELL_SAYS_CONNECTED = 4, LEO_CELL_SAYS_WIFI = 8, LEO_CELL_SAYS_PLANE = 16 };
#define LEO_CELL_NOTIFY "org.htcleo.cell"
#define LEO_CELL_SOCKET "/private/var/run/leo-cell.sock"  /* in RAM; takes exactly LEO_CELL_LOGIN_MAX bytes: the password */
#endif
