/* Sun or moon now. Weather keeps the sign of the moment it was asked; by the morning that is still a moon.
 * Yahoo's numbers have four pairs, night and day: 27 28 mostly cloudy, 29 30 partly cloudy, 31 32 clear, 33 34 fair. Everything else stays.
 * now: seconds since 2001 GMT, also before that; east: the city's seconds from GMT; rise, set: its HHMM. Plain C: test/skytime_test.c */
#ifndef SKYTIME_H
#define SKYTIME_H
#include <math.h>

static int sky_code_now(int code, double now, double east, int rise, int set)
{
    double t = now + east;
    int s, clock, day;

    if (code < 27 || code > 34 || rise == set || rise < 0 || set < 0 || rise > 2359 || set > 2359 || fabs(east) > 15 * 3600)
        return code;                                    /* rise == set: not known, or it does not rise */
    s = (int)(t - floor(t / 86400) * 86400);
    clock = s / 3600 * 100 + s / 60 % 60;
    day = rise < set ? clock >= rise && clock < set : clock >= rise || clock < set;
    return code - !(code & 1) + day;                    /* the odd one is the night */
}
#endif
