/* When the player stops waiting: seconds by the phone's own clock. part: 1, only on the test card less. */
#ifndef LIMIT_H
#define LIMIT_H
enum { WAIT_SERVER = 300, WAIT_INDEX = 180, WAIT_FILM = 90 };
/* opening: no picture yet; waits: the wheel turns since then, 0 = it does not; reads: the server has given the film since then, 0 = not yet */
static inline int too_long(int opening, double waits, double reads, double now, double part) {
	if (!waits) return 0;
	return opening ? reads ? now - reads >= WAIT_INDEX * part : now - waits >= WAIT_SERVER * part : now - waits >= WAIT_FILM * part;
}
#endif
