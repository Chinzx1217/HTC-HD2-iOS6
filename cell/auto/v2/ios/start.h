/* The switch "start the SIM by itself" and the choice 2G / 3G: what leo-cell tells the kernel (kern.leocellnets). No system calls; test_start.c runs it. */
#ifndef LEO_START_H
#define LEO_START_H
#include "leo_cell_abi.h"
#include "leo_cell_nets.h"
struct leo_start_want {
	int known;      /* the files were looked at: without that nothing is said, and without a word the kernel starts nothing */
	int start;      /* the switch; not in the file = on */
	int type;       /* of the page: 0 = the phone chooses, 1 = 3G only, 2 = 2G only */
};
struct leo_start_brain { int begun, start, rest; unsigned typed; };
/* Once a second. told = the kernel knows about airplane mode. */
void leo_start_step(struct leo_start_brain *, const struct leo_cell_nets *, const struct leo_cell_state *, const struct leo_start_want *, int told, int (*order)(unsigned what, unsigned value));
#endif
