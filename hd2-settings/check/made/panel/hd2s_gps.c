#include "hd2s_gps.h"

static int good(long long asked) { return asked >= 0 && asked <= LEO_GPS_SEEN_MAX; }

int hd2s_gps_on(long long asked, const struct leo_gps_state *s)
{
	return good(asked) && (unsigned)asked != s->seen ? (int)(asked & 1) : s->on != 0;
}
int hd2s_gps_next(long long asked, const struct leo_gps_state *s, int on)
{
	unsigned n = good(asked) ? (unsigned)asked : 0;
	if (s->seen > n && s->seen <= LEO_GPS_SEEN_MAX) n = s->seen;
	n = n / 2 + 1;
	if (n > LEO_GPS_SEEN_MAX / 2) n = 1;
	return (int)(n * 2 + (on != 0));
}
int hd2s_gps_shown(long long asked, const struct leo_gps_state *s)
{
	if (s->state >= LEO_GPS_STATES) return LEO_GPS_OFF;
	return s->state == LEO_GPS_OFF && hd2s_gps_on(asked, s) ? LEO_GPS_STARTING : (int)s->state;
}
