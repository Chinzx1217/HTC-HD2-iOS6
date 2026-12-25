/* Which place Weather may use when no new position comes. Plain C, so that it can be tested on a PC (test\choose_test.c). */
#ifndef LEO_WEATHER_CHOOSE_H
#define LEO_WEATHER_CHOOSE_H

typedef struct { double latitude, longitude, accuracy /* metres */, time /* seconds since 1970 */; } LeoPlace;

enum {
    LEO_WAIT = 8,                   /* seconds for a new position before the last one is shown; the search goes on */
    LEO_OLDEST = 7 * 24 * 3600,     /* the last place is used for a week */
    LEO_CLOCK = 3600,               /* a time so far ahead is a clock that was wrong */
    LEO_COARSEST = 20000,           /* metres: further off is another town's weather */
    LEO_ALLOWED = 3                 /* kCLAuthorizationStatusAuthorized of iOS 6 */
};

int leo_place_usable(const LeoPlace *p, double now);
/* the newer usable one of two (either may be NULL), or NULL; always NULL unless Location Services is on and Weather is allowed */
const LeoPlace *leo_place_choose(const LeoPlace *a, const LeoPlace *b, double now, int services, int status);
LeoPlace leo_place_rounded(LeoPlace p);     /* to 0.01 degree, about 1 km */
/* 1 = the kept place has to go: Weather itself was refused, not only the switch for all apps */
int leo_place_forget(int services, int status);
#endif
