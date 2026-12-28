/* leo_gps_dark=1: the receiver while the screen is dark. iOS can hold the GPS open all night, and indoors the search would then run 15 of every 17 minutes.
 * Dark and no position in the last 15 minutes: two minutes of search altogether, then half an hour of rest. A start that fails: five minutes of rest.
 * Screen on, a position in the last 15 minutes (somebody navigates), the settings page or the serial line: exactly as without the word.
 * Light ends a rest. No system calls: test.c runs it on the PC. Times in ns. One thread only. */
#ifndef LEO_GPS_DARK_H
#define LEO_GPS_DARK_H
#define LEO_GPS_DARK_S 1000000000ULL
enum { LEO_GPS_DARK_SEARCH = 120, LEO_GPS_DARK_REST = 1800, LEO_GPS_DARK_FAILED = 300, LEO_GPS_DARK_FIX = 900 };
struct leo_gps_dark { uint64_t last, spent, fix, rest; };
static int leo_gps_dark_free(struct leo_gps_dark *d, uint64_t now, int dark)
{
	if (!dark) {
		d->spent = d->rest = 0;
		return 1;
	}
	return d->fix && now - d->fix < LEO_GPS_DARK_FIX * LEO_GPS_DARK_S;
}
/* every pass of a search. 1 = stop now, the rest has begun */
static int leo_gps_dark_step(struct leo_gps_dark *d, uint64_t now, int dark, int position)
{
	const uint64_t passed = d->last && now > d->last ? now - d->last : 0;

	d->last = now;
	if (position)
		d->fix = now;
	if (leo_gps_dark_free(d, now, dark))
		return 0;
	if (passed < 5 * LEO_GPS_DARK_S)	/* longer: another search, or the thread stood still */
		d->spent += passed;
	if (d->spent < LEO_GPS_DARK_SEARCH * LEO_GPS_DARK_S)
		return 0;
	d->spent = 0;
	d->rest = now + LEO_GPS_DARK_REST * LEO_GPS_DARK_S;
	return 1;
}
/* a search ended with an error */
static void leo_gps_dark_failed(struct leo_gps_dark *d, uint64_t now, int dark)
{
	if (!leo_gps_dark_free(d, now, dark))
		d->rest = now + LEO_GPS_DARK_FAILED * LEO_GPS_DARK_S;
}
/* before a search. 1 = not now */
static int leo_gps_dark_rests(struct leo_gps_dark *d, uint64_t now, int dark)
{
	return !leo_gps_dark_free(d, now, dark) && d->rest > now;
}
#endif