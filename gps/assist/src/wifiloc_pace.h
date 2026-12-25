/* When the radio may scan for locationd, and how old the driver's list of networks is.
 * No system calls, so test\test_wifiloc.c can run it on the PC. Times are milliseconds of a clock that never jumps.
 *
 * The driver's list carries a number that grows with every finished scan, but no time. A list that was already there at the first
 * look is of unknown age and is never used. After that a new list is taken to be as old as the last look that still saw the old
 * number: that can only be too old, never too young. */
#ifndef WIFILOC_PACE_H
#define WIFILOC_PACE_H

enum { WL_FRESH = 20000,        /* a list younger than this answers without the radio */
       WL_GAP = 15000,          /* from one start of the radio to the next */
       WL_LIMIT = 25000,        /* the driver gives a scan up after 20 s */
       WL_LOOK = 5000,          /* time between two looks while nothing waits */
       WL_LOOK_BUSY = 500 };    /* and while locationd waits */
enum { WL_NONE, WL_SCAN, WL_LIST, WL_WAIT, WL_BUSY, WL_FAIL };

typedef struct {
	int looked, dated, waiting;     /* waiting: 0, WL_SCAN or WL_LIST */
	unsigned generation, asked;     /* asked: the number when the scan was asked for */
	long long last_look, taken, started, radio;
	int radio_used;
} wl_pace;

static void wl_look(wl_pace *p, long long now, unsigned generation)
{
	if (p->looked && generation != p->generation) {
		p->dated = 1;
		p->taken = p->last_look;
	}
	p->looked = 1;
	p->generation = generation;
	p->last_look = now;
}

/* locationd wants a scan. WL_SCAN: ask the driver (then wl_refused if it does not take it); WL_LIST: the list there is still
 * good, answer from the timer; WL_BUSY / WL_FAIL: no. */
static int wl_ask(wl_pace *p, long long now, int joined, unsigned generation)
{
	if (joined)                     /* else nobody looked at the driver, and that must not count as a look */
		wl_look(p, now, generation);
	if (p->waiting)
		return WL_BUSY;
	if (!joined)
		return WL_FAIL;
	if (p->dated && now - p->taken < WL_FRESH)
		return p->waiting = WL_LIST;
	if (p->radio_used && now - p->radio < WL_GAP)
		return WL_BUSY;
	p->radio_used = 1;
	p->radio = p->started = now;
	p->asked = generation;
	return p->waiting = WL_SCAN;
}

static void wl_refused(wl_pace *p) { p->waiting = 0; }

/* From the timer. WL_LIST: hand the list over now, wl_age says how old it is; WL_FAIL: tell locationd it failed. */
static int wl_poll(wl_pace *p, long long now, int joined, unsigned generation, int result)
{
	int was = p->waiting, say = WL_WAIT;
	if (joined)
		wl_look(p, now, generation);
	if (!was)
		return WL_NONE;
	if (!joined)
		say = WL_FAIL;
	else if (was == WL_LIST)
		say = result ? WL_FAIL : WL_LIST;
	else if (generation != p->asked)
		say = result ? WL_FAIL : WL_LIST;
	else if (now - p->started > WL_LIMIT)
		say = WL_FAIL;
	if (say != WL_WAIT)
		p->waiting = 0;
	return say;
}

static int wl_age(const wl_pace *p, long long now)
{
	long long age = now - p->taken;
	return age < 0 ? 0 : age > 3600000 ? 3600000 : (int)age;
}

static void wl_address(char out[18], const unsigned char a[6])
{
	static const char hex[] = "0123456789abcdef";
	for (int i = 0; i < 6; ++i) {
		out[3 * i] = hex[a[i] >> 4];
		out[3 * i + 1] = hex[a[i] & 15];
		out[3 * i + 2] = i < 5 ? ':' : 0;
	}
}
#endif
