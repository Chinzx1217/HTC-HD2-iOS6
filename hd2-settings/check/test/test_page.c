/* hd2s_risky.c and hd2s_check.c on the PC */
#include <stdio.h>
#include <string.h>
#include "hd2s_risky.h"
#include "hd2s_check.h"
static int bad;
static void must(int ok, const char *text) { if (!ok) { ++bad; printf("WRONG %s\n", text); } }
static struct hd2s_values v;
static int is(int part, int state, const char *text) { struct hd2s_verdict r = hd2s_verdict(part, &v); return (int)r.state == state && !strcmp(r.text, text); }

int main(void)
{
	struct leo_hd2_state s = { 0 };
	struct leo_test_state t = { 0 };
	struct leo_check_state c = { 0 };
	t.seen = 5; s.on = 1 << LEO_HD2_SPEED | 1 << LEO_HD2_PICTURE; s.gpu = LEO_GL_GOOD; c.touch = 1; t.level = leo_test_with(0, LEO_T_STANDBY, 3);
	must(hd2s_risky(-1, LEO_R_GPU, &s, &t, &c) == 1 && hd2s_risky(-1, LEO_R_SPEED, &s, &t, &c) == 1 && hd2s_risky(-1, LEO_T_PICTURE, &s, &t, &c) == 1 && hd2s_risky(-1, LEO_R_TOUCH, &s, &t, &c) == 1 && hd2s_risky(-1, LEO_T_STANDBY, &s, &t, &c) == 3, "what the kernel does");
	must(hd2s_risky(6 << 4, LEO_R_GPU, &s, &t, &c) == 0 && hd2s_risky(5 << 4, LEO_R_GPU, &s, &t, &c) == 1, "a wish counts until it was carried out");
	must(hd2s_risky(6 << 4 | 2, LEO_R_GPU, &s, &t, &c) == 1 && hd2s_risky(1LL << 40, LEO_R_GPU, &s, &t, &c) == 1, "impossible wishes do not count");
	unsigned n = leo_note_make(LEO_WHY_CRASH, 1u << LEO_R_GPU | 1u << LEO_T_FAST, 0x1234);
	must(leo_note_why(n) == LEO_WHY_CRASH && leo_note_lost(n) == (1u << LEO_R_GPU | 1u << LEO_T_FAST) && leo_note_number(n) == 0x1234, "the note in one word and back");
	must(leo_note_lost(leo_note_make(1, LEO_R_ALL, 0)) == LEO_R_ALL, "all keys fit");
	must(!strcmp(hd2s_why(n), "WHY_CRASH") && hd2s_news(n, -1) && hd2s_news(n, 7) && !hd2s_news(n, 0x1234), "told once");
	must(!hd2s_why(leo_note_make(LEO_WHY_CRASH, 0, 3)) && !hd2s_why(0) && !hd2s_why(leo_note_make(LEO_WHY_NOTHING, 0, 3)) && !hd2s_news(leo_note_make(LEO_WHY_NO_RECORD, 0, 0), -1), "nothing to say");

	v.waited = -1; v.test.acc_ms = v.test.raw_ms = -1; v.check.sensor[0].raw = v.check.sensor[0].age_ms = v.check.sensor[1].raw = v.check.sensor[1].age_ms = -1;
	for (int i = 0; i < HD2S_PARTS; ++i) must(hd2s_verdict(i, &v).state != HD2S_WORKS, "nothing known: nothing works");
	v.has_test = v.has_check = v.has_gps = v.has_gl = v.has_wifi = v.has_battery = 1;
	v.check.have = 0x1fe; v.check.sensor[0].have = v.check.sensor[1].have = 1; v.gps.have = LEO_GPS_RECEIVER; v.gl.have = LEO_HD2_ALL;
	must(is(HD2S_MOTION, HD2S_UNTESTED, "HC_UNTESTED") && is(HD2S_LIGHT, HD2S_UNTESTED, "HC_UNTESTED"), "not asked: not tested");
	v.waited = 2; must(is(HD2S_MOTION, HD2S_CHECKING, "HC_CHECKING") && is(HD2S_COMPASS, HD2S_CHECKING, "HC_CHECKING") && is(HD2S_LIGHT, HD2S_CHECKING, "HC_CHECKING"), "asked: it has some seconds");
	v.waited = HD2S_WAIT; must(is(HD2S_MOTION, HD2S_FAILS, "HC_FAILS") && is(HD2S_COMPASS, HD2S_FAILS, "HC_FAILS") && is(HD2S_LIGHT, HD2S_FAILS, "HC_FAILS") && is(HD2S_NEAR, HD2S_FAILS, "HC_FAILS"), "no answer in time");
	v.test.acc_ms = 100; must(is(HD2S_MOTION, HD2S_FAILS, "HC_FAILS"), "zeros are no value"); v.test.acc[2] = -256; must(is(HD2S_MOTION, HD2S_WORKS, "HC_WORKS"), "lies on the table");
	v.test.acc_ms = 60000; must(is(HD2S_MOTION, HD2S_FAILS, "HC_FAILS"), "an old value does not count");
	v.test.sample = 3; v.test.raw_ms = 50; v.test.raw[1] = -40; must(is(HD2S_COMPASS, HD2S_WORKS, "HC_WORKS"), "compass");
	v.check.sensor[0].raw = 0; v.check.sensor[0].age_ms = 20; must(is(HD2S_LIGHT, HD2S_WORKS, "HC_WORKS"), "dark is a value");
	v.check.sensor[1].raw = 0; v.check.sensor[1].age_ms = 20; v.near_seen = hd2s_near_seen(0, &v.check); must(v.near_seen == 2 && is(HD2S_NEAR, HD2S_SAYS, "HC_COVER_IT"), "far only: not proven");
	v.check.sensor[1].raw = 1; v.near_seen = hd2s_near_seen(v.near_seen, &v.check); must(v.near_seen == 3 && is(HD2S_NEAR, HD2S_WORKS, "HC_WORKS"), "both seen");
	must(is(HD2S_BATTERY, HD2S_FAILS, "HC_FAILS"), "no voltage"); v.mv = 3987; must(is(HD2S_BATTERY, HD2S_WORKS, "HC_WORKS") && hd2s_milliwatts(4000, -210) == 840 && hd2s_milliwatts(4000, 500) == 2000, "battery");
	must(is(HD2S_WIFI, HD2S_SAYS, "HC_NOT_CONNECTED"), "Wi-Fi not connected"); v.wifi_connected = 1; v.rssi = -60; must(is(HD2S_WIFI, HD2S_WORKS, "HC_WORKS"), "Wi-Fi");
	must(is(HD2S_SIGNAL, HD2S_UNTESTED, "HC_UNTESTED"), "modem not asked"); v.check.radio_ask = LEO_RUN_NOW; must(is(HD2S_SIGNAL, HD2S_CHECKING, "HC_CHECKING"), "modem has more time");
	v.check.radio_ask = LEO_RUN_DONE; v.check.radio = LEO_RADIO_OFF; must(is(HD2S_SIGNAL, HD2S_SAYS, "HC_RADIO_OFF"), "radio off is an answer");
	v.check.radio = LEO_RADIO_ON; must(is(HD2S_SIGNAL, HD2S_SAYS, "HC_NO_SIGNAL"), "no signal"); v.check.signal = -85; must(is(HD2S_SIGNAL, HD2S_WORKS, "HC_WORKS"), "signal"); v.check.radio_ask = LEO_RUN_FAILED; must(is(HD2S_SIGNAL, HD2S_FAILS, "HC_FAILS"), "modem silent");
	must(is(HD2S_GPS, HD2S_SAYS, "GPS_IS_OFF"), "GPS off"); v.gps.state = LEO_GPS_SEARCHING; must(is(HD2S_GPS, HD2S_SAYS, "GPS_SEARCHES"), "GPS indoors is no failure"); v.gps.heard = 2; must(is(HD2S_GPS, HD2S_WORKS, "HC_WORKS"), "GPS hears satellites"); v.gps.state = LEO_GPS_FAILED; must(is(HD2S_GPS, HD2S_FAILS, "HC_FAILS"), "GPS failed");
	must(is(HD2S_BLUETOOTH, HD2S_SAYS, "GPS_IS_OFF"), "Bluetooth off"); v.check.bt_power = 1; v.check.bt_rx = 90; must(is(HD2S_BLUETOOTH, HD2S_WORKS, "HC_WORKS"), "Bluetooth answers"); v.check.bt_patch = LEO_BT_PATCH_FAILED; must(is(HD2S_BLUETOOTH, HD2S_FAILS, "HC_FAILS"), "Bluetooth patch");
	must(is(HD2S_GPU, HD2S_SAYS, "GPS_IS_OFF"), "GPU off"); v.gl.gpu_backs = 1; must(is(HD2S_GPU, HD2S_FAILS, "HC_FAILS"), "GPU went back"); v.gl.gpu = LEO_GL_GOOD; must(is(HD2S_GPU, HD2S_WORKS, "HC_WORKS"), "GPU");
	v.check.card_reads = 900; must(is(HD2S_CARD, HD2S_WORKS, "HC_WORKS"), "card"); v.check.card_failed = 1; must(is(HD2S_CARD, HD2S_SAYS, "HC_CARD_ERRORS"), "card with errors"); v.check.card_stopped = 1; must(is(HD2S_CARD, HD2S_FAILS, "HC_FAILS"), "card stopped");
	printf(bad ? "%d WRONG\n" : "ALL OK\n", bad);
	return bad != 0;
}
