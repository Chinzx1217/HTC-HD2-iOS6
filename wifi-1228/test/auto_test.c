/* The rules of wifi_auto.c against a made-up driver: one network of its own, tried again by itself at 3, 13, 23.. s and then each 60 s,
 * a scan takes 4 s, a join 6 s, and nothing is accepted while it joins. Made-up names only. */
#include <stdio.h>
#include <string.h>
#include "../daemon/wifi_auto.h"

enum { IDLE = 2, JOINING = 3, UP = 4, N = 4 };
static const char *const names[N] = {"Alpha", "Beta", "Gamma", "Delta"};
static struct { int air, saved, secure, key_ok, rssi; } net[N];
static struct { int state, target, own, scanning, scan_end, join_end, lost, tries, list[N]; unsigned gen; } d;
static int now, scans, joins, joined_last, fails, lit, off;

static struct leo_auto_name name(int i)
{
	struct leo_auto_name n = {0};
	if (i >= 0) { n.len = (unsigned char)strlen(names[i]); memcpy(n.ssid, names[i], n.len); }
	return n;
}
static int find(const struct leo_auto_name *n) { for (int i = 0; i < N; ++i) { struct leo_auto_name x = name(i); if (leo_auto_same(&x, n)) return i; } return -1; }
static int begin(int i) { d.state = JOINING; d.target = i; d.join_end = now + 6; return 0; }
static int scan(void) { if (d.state == JOINING) return -1; ++scans; d.scanning = 1; d.scan_end = now + 4; return 0; }
static int join(const struct leo_auto_name *n) { int i = find(n); if (i < 0 || !net[i].saved) return -1; ++joins; joined_last = i; return begin(i); }
static int back(const struct leo_auto_name *n) { return begin(find(n)); }
static int saved(struct leo_auto_net *o, int most) { int k = 0; for (int i = 0; i < N && k < most; ++i) if (net[i].saved) { o[k].name = name(i); o[k].secure = net[i].secure; o[k++].rssi = 0; } return k; }
static int seen(struct leo_auto_net *o, int most) { int k = 0; for (int i = 0; i < N && k < most; ++i) if (d.list[i]) { o[k].name = name(i); o[k].secure = net[i].secure == 9 ? 0 : 1; o[k++].rssi = net[i].rssi; } return k; }
static const struct leo_auto_ops ops = {scan, join, back, saved, seen};
static struct leo_auto a;

static void second(void)
{
	++now;
	if (d.scanning && now >= d.scan_end) { d.scanning = 0; ++d.gen; for (int i = 0; i < N; ++i) d.list[i] = net[i].air; }
	if (d.state == JOINING && now >= d.join_end) {
		if (net[d.target].air && net[d.target].key_ok) { d.state = UP; d.own = d.target; }
		else { d.state = IDLE; d.lost = now; d.tries = 0; }
	}
	if (d.state == UP && !net[d.target].air) { d.state = IDLE; d.lost = now; d.tries = 0; }
	if (d.state == IDLE && d.own >= 0 && lit && !off && now - d.lost >= (d.tries < 3 ? 3 + 10 * d.tries : 60 * d.tries - 90)) { ++d.tries; begin(d.own); }
	if (!lit || off) { d.state = IDLE; d.lost = now; d.tries = 0; }
	struct leo_auto_in in = {0};
	in.now = (unsigned long long)now; in.state = d.state; in.scanning = d.scanning; in.lit = lit; in.off = off; in.generation = d.gen;
	in.name = d.state == JOINING || d.state == UP ? name(d.target) : name(-1);
	in.own = name(d.own);
	leo_auto_step(&a, &in, &ops);
}
static void run(int s) { while (s--) second(); }
static int until(int i, int most) { for (int k = 0; k < most; ++k) { second(); if (d.state == UP && d.target == i) return k + 1; } return -1; }
static void reset(int own)
{
	memset(&a, 0, sizeof a); memset(&d, 0, sizeof d); memset(net, 0, sizeof net);
	d.state = IDLE; d.own = own; d.target = -1; now = 1000; d.lost = now; scans = joins = 0; joined_last = -1; lit = 1; off = 0;
	for (int i = 0; i < N; ++i) { net[i].secure = net[i].key_ok = 1; net[i].rssi = -60 - i; }
}
static void check(const char *what, int ok) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); fails += !ok; }

int main(void)
{
	int t;
	reset(0); net[0].air = net[0].saved = net[1].air = net[1].saved = 1;
	t = until(0, 60); printf("      start: own network after %d s\n", t); check("start: the driver's own network, none of our joins", t > 0 && !joins);
	run(600); check("connected: no scan and no join at all", !scans && !joins);
	net[0].air = 0; t = until(1, 120); printf("      change over after %d s\n", t); check("lost A, B is there: B is joined", t > 0 && t < 45 && joins == 1);
	net[0].air = 1; run(900); check("A is back: B stays", d.target == 1 && d.state == UP && joins == 1);

	reset(0); net[0].air = net[0].saved = net[1].saved = 1; until(0, 60); net[0].air = 0; run(1800);
	printf("      nothing there: %d scans in 30 minutes\n", scans); check("nothing found: nothing joined, few scans", !joins && scans >= 3 && scans <= 10 && d.own == 0);
	net[0].air = 1; t = until(0, 200); printf("      the own network again after %d s\n", t); check("the own network comes back: driver joins it", t > 0);
	net[0].air = 0; run(1200); net[1].air = 1; t = until(1, 400); printf("      B appears late, joined after %d s\n", t); check("B appears late: joined", t > 0);
	net[1].air = 0; run(700); lit = 0; run(3600); t = scans; run(3600); check("dark: no scan", scans == t);
	net[0].air = 1; net[0].saved = 1; lit = 1; t = until(0, 90); printf("      screen on, other network after %d s\n", t); check("screen on: looks at once again", t > 0 && t < 45);

	reset(0); net[0].air = net[0].saved = net[1].air = net[1].saved = 1; until(0, 60); begin(1); t = until(1, 30); check("by hand from A to B", t > 0 && !joins);
	net[1].air = 0; run(100); check("left by hand: A is not taken back at once", d.own == 1 && !joins);
	t = until(0, 200); printf("      A after %d s more\n", t); check("... but later", t > 0);

	reset(0); net[0].air = net[0].saved = net[1].air = net[1].saved = 1; until(0, 60); net[2].air = 1; net[2].key_ok = 0; begin(2); run(40); check("a wrong password by hand: we stay out of it", !joins);

	reset(0); for (int i = 0; i < 3; ++i) net[i].air = net[i].saved = 1; net[1].key_ok = 0; until(0, 60); net[0].air = 0; t = until(2, 120);
	printf("      B refuses, C after %d s\n", t); check("B refuses: C is joined", t > 0 && joins == 2);
	reset(0); net[0].air = net[0].saved = net[1].air = net[1].saved = 1; net[1].key_ok = 0; until(0, 60); net[0].air = 0; run(500); check("B refuses: tried once in 10 minutes", joins == 1);
	net[0].air = 1; t = until(0, 200); printf("      own after %d s\n", t); check("... and A is found again", t > 0);
	reset(0); net[0].air = net[0].saved = net[1].air = net[1].saved = 1; net[1].secure = 9; until(0, 60); net[0].air = 0; run(600); check("same name, other security: not joined", !joins);
	reset(-1); net[1].air = net[1].saved = net[2].air = net[2].saved = 1; net[2].rssi = -40; t = until(2, 90); printf("      after a start without an own one: %d s\n", t); check("start without an own network: the strongest saved one", t > 0);
	reset(0); net[1].air = net[1].saved = net[0].saved = 1; t = until(1, 120); printf("      start away from home: %d s\n", t); check("start, own network not there: another saved one", t > 0);
	reset(0); net[0].air = net[0].saved = net[1].air = net[1].saved = 1; until(0, 60); off = 1; run(300); check("switched off: nothing", !scans && !joins); net[0].air = 0; off = 0; t = until(1, 120); check("switched on again: joins", t > 0);
	reset(0); net[0].air = net[0].saved = 1; until(0, 60); net[0].air = 0; run(1800); check("only one network saved: no scan of ours", !scans);
	printf("%s\n", fails ? "FAILED" : "ALL OK");
	return fails;
}
