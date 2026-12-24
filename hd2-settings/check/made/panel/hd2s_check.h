/* "Hardware Check": what the values of the kernel say about each part that is checked by itself. Without UIKit: tested on the PC. Own code.
 * WORKS only with a value that was really read just now; FAILS only after a failure or after the time a part needs to answer.
 * Everything else is said as it is (off, searching, not connected) and is no verdict. */
#ifndef HD2S_CHECK_H
#define HD2S_CHECK_H
#include "leo_hd2.h"
#include "leo_test.h"
#include "leo_check.h"
#include "leo_gps.h"
#include "hd2s_memory.h"
enum hd2s_state { HD2S_UNTESTED, HD2S_CHECKING, HD2S_WORKS, HD2S_FAILS, HD2S_SAYS /* no verdict, only its text */ };
enum { HD2S_BATTERY, HD2S_WIFI, HD2S_SIGNAL, HD2S_GPS, HD2S_MOTION, HD2S_COMPASS, HD2S_LIGHT, HD2S_NEAR, HD2S_BLUETOOTH, HD2S_GPU, HD2S_MEMORY, HD2S_CARD, HD2S_PARTS };
enum { HD2S_WAIT = 6, HD2S_RADIO_WAIT = 32, HD2S_FRESH_MS = 3000 };
/* has_...: the node or service answered in this look */
struct hd2s_values {
	int has_battery, mv, has_ma, ma, has_percent, percent;  /* percent: estimated */
	int has_wifi, wifi_connected, rssi;                     /* rssi 0 = not known */
	int has_gl, has_test, has_check, has_gps, has_memory;
	struct leo_hd2_state gl;
	struct leo_test_state test;
	struct leo_check_state check;
	struct leo_gps_state gps;
	struct hd2s_memory memory;
	int waited;                                             /* seconds since the page asked for the sensors, < 0 = it did not */
	int near_seen;                                          /* hd2s_near_seen: 1 near, 2 far, 3 both since the page is open */
};
struct hd2s_verdict { enum hd2s_state state; const char *text; };  /* key of HD2Settings.strings */
struct hd2s_verdict hd2s_verdict(int part, const struct hd2s_values *v);
int hd2s_near_seen(int seen, const struct leo_check_state *c);
/* milliwatts, always >= 0; which way it flows says the sign of the current */
int hd2s_milliwatts(int mv, int ma);
#endif
