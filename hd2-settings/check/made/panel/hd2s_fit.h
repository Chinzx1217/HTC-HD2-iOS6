/* Compass calibration without UIKit: collects positions in which the phone was held still and finds the fixed error (hard iron)
 * and the axis map. The maths and the limits are those of compass\axis_fit.py and compass\bias\evaluate.py; test_fit.py compares them.
 * Own code. */
#ifndef HD2S_FIT_H
#define HD2S_FIT_H
#include "leo_test.h"
enum { HD2S_HOLDS = 48, HD2S_WANTED = 12, HD2S_LEAST = 10, HD2S_POSITIONS = 8, HD2S_STILL_MS = 1000 };
/* gravity goes along: z- (screen up), z+ (screen down), y- (upright), y+ (upside down), x- (left edge down), x+ (right edge down) */
enum { HD2S_UP, HD2S_DOWN, HD2S_UPRIGHT, HD2S_HEAD, HD2S_LEFT, HD2S_RIGHT, HD2S_SIDES };
enum hd2s_say { HD2S_NO_VALUES, HD2S_NEAR_METAL, HD2S_MOVES, HD2S_STAY, HD2S_NEXT };
struct hd2s_hold { double g[3], r[3]; int dac[3]; };          /* gravity (length 1) in iOS axes, field in chip axes */
struct hd2s_run {
	struct hd2s_hold hold[HD2S_HOLDS];
	int count, sides;                                          /* sides: 1 << HD2S_... */
	double first_g[3], first_r[3], sum_g[3], sum_r[3];         /* since the phone lies still */
	int dac[3], n, taken;
	unsigned sample;
	long long since, last;
};
struct hd2s_result { int clear, enough, map, dac[3], bias[3], used, positions; double misfit, second, strength, even; };

/* one look at the kernel's values; now = milliseconds of a clock that only goes on. *fresh = 1: a position was taken */
enum hd2s_say hd2s_feed(struct hd2s_run *run, const struct leo_test_state *t, long long now, int *fresh);
/* 1 = the six sides are there and enough positions */
int hd2s_ready(const struct hd2s_run *run);
/* the side to be held next, HD2S_SIDES = only tilted ones are missing */
int hd2s_side(const struct hd2s_run *run);
void hd2s_solve(const struct hd2s_hold *hold, int count, struct hd2s_result *out);
/* the map to be stored: 0 = the one in use is right (it or its exact opposite won), else the winner */
int hd2s_new_map(int winner, int in_use);
#endif
