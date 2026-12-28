/* The switches of the HTC clock (Settings > HTC HD2 > Extras). The same file is used by the page and by htcclock.c in SpringBoard.
 * Domain org.htcleo.hd2settings, all numbers. After a change the page writes the domain and posts CLOCK_CHANGED (notify_post), the same signal as for
 * the other extras. CLOCK_READY has a notify state: 0 = the clock is not possible (no pictures, or after a crash): the page does not show the rows;
 * 1 = possible; 2 = possible, but it is on and found no room: every page of the home screen is full.
 * The rows below the first one only while HtcClock is 1. */
#ifndef CLOCK_CHOICE_H
#define CLOCK_CHOICE_H
#define CLOCK_CHANGED "org.htcleo.hd2settings.extras"
#define CLOCK_READY "org.htcleo.hd2settings.clockready"
#define X_CLOCK "HtcClock"              /* 0 1, not there = 0 */
#define X_CLOCK_24 "ClockHours"         /* 0 as the phone, 1 twelve hours, 2 twenty-four, not there = 0 */
#define X_CLOCK_SECONDS "ClockSeconds"  /* 0 1, not there = 0 */
#define X_CLOCK_CITY "ClockCity"        /* 0 1, not there = 1 */
#define X_CLOCK_DATE "ClockDate"        /* 0 1, not there = 0: below the city, in the place of the words for the weather */
#define X_CLOCK_DEGREES "ClockDegrees"  /* 0 1, not there = 1: temperature, highest and lowest of today */
#define X_CLOCK_UNIT "ClockUnit"        /* 0 as in Weather, 1 Celsius, 2 Fahrenheit, not there = 0 */
#define X_CLOCK_PAGE "ClockPage"        /* 0 = first page of the home screen, not there = 0; a number too high = the last page */
#define X_CLOCK_FLIP "ClockFlip"        /* 0 1, not there = 1 */
#define X_CLOCK_TAP "ClockTap"          /* 0 1, not there = 1: the weather over the whole screen */
#endif
