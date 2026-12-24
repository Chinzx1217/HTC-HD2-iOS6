/* The logic of the page's part "GPS", without UIKit: tested on the PC. Own code.
 * The page's file has one number: a count that rises with every change, times 2, plus 1 for on. */
#ifndef HD2S_GPS_H
#define HD2S_GPS_H
#include "leo_gps.h"
/* asked: the number in the file, < 0 = none. The wish while the daemon has not carried it out, then what the kernel does */
int hd2s_gps_on(long long asked, const struct leo_gps_state *s);
/* the number for a change */
int hd2s_gps_next(long long asked, const struct leo_gps_state *s, int on);
/* LEO_GPS_..., for the row "Receiver": just switched on counts as starting */
int hd2s_gps_shown(long long asked, const struct leo_gps_state *s);
#endif
