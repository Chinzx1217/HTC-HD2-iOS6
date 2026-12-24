#include "hd2s_check.h"

static struct hd2s_verdict say(enum hd2s_state state, const char *text) { struct hd2s_verdict v; v.state = state; v.text = text; return v; }
#define WORKS say(HD2S_WORKS, "HC_WORKS")
#define FAILS say(HD2S_FAILS, "HC_FAILS")
#define UNTESTED say(HD2S_UNTESTED, "HC_UNTESTED")
#define CHECKING say(HD2S_CHECKING, "HC_CHECKING")
#define NOT_THERE say(HD2S_SAYS, "HC_NOT_THERE")     /* this kernel cannot tell */

static int fresh(int ms) { return ms >= 0 && ms <= HD2S_FRESH_MS; }
/* a sensor without a value: how long did it have? */
static struct hd2s_verdict silent(int waited, int wait) { return waited < 0 ? UNTESTED : waited < wait ? CHECKING : FAILS; }

static struct hd2s_verdict sensor(const struct leo_check_sensor *s, int waited)
{
	if (!s->have) return NOT_THERE;
	if (s->raw >= 0 && fresh(s->age_ms)) return WORKS;
	return silent(waited, HD2S_WAIT);
}

int hd2s_near_seen(int seen, const struct leo_check_state *c)
{
	const struct leo_check_sensor *s = &c->sensor[1];
	return s->have && s->raw >= 0 && fresh(s->age_ms) ? seen | (s->raw ? 1 : 2) : seen;
}

int hd2s_milliwatts(int mv, int ma)
{
	long long p = (long long)mv * ma / 1000;
	return (int)(p < 0 ? -p : p);
}

struct hd2s_verdict hd2s_verdict(int part, const struct hd2s_values *v)
{
	const struct leo_check_state *c = &v->check;
	const int *a = v->test.acc, *r = v->test.raw;
	struct hd2s_verdict near_;
	switch (part) {
	case HD2S_BATTERY:
		return v->has_battery && v->mv >= 2500 && v->mv <= 4500 ? WORKS : FAILS;
	case HD2S_WIFI:
		if (!v->has_wifi) return FAILS;
		return !v->wifi_connected ? say(HD2S_SAYS, "HC_NOT_CONNECTED") : v->rssi < 0 ? WORKS : say(HD2S_SAYS, "HC_CONNECTED");
	case HD2S_SIGNAL:
		if (!v->has_check || !(c->have >> LEO_CH_RADIO & 1)) return NOT_THERE;
		if (c->radio_ask == LEO_RUN_NEVER) return UNTESTED;
		if (c->radio_ask == LEO_RUN_NOW) return silent(v->waited, HD2S_RADIO_WAIT);
		if (c->radio_ask != LEO_RUN_DONE || c->radio == LEO_RADIO_UNKNOWN) return FAILS;
		return c->radio == LEO_RADIO_OFF ? say(HD2S_SAYS, "HC_RADIO_OFF") : c->signal < 0 ? WORKS : say(HD2S_SAYS, "HC_NO_SIGNAL");
	case HD2S_GPS:
		if (!v->has_gps || !(v->gps.have & LEO_GPS_RECEIVER)) return NOT_THERE;
		if (v->gps.state == LEO_GPS_FAILED) return FAILS;
		if (v->gps.state == LEO_GPS_FIX || (v->gps.state == LEO_GPS_SEARCHING && v->gps.heard)) return WORKS;
		return v->gps.state == LEO_GPS_SEARCHING ? say(HD2S_SAYS, "GPS_SEARCHES") : v->gps.state == LEO_GPS_STARTING ? say(HD2S_SAYS, "GPS_STARTS")
			: v->gps.state == LEO_GPS_OFF ? say(HD2S_SAYS, "GPS_IS_OFF") : say(HD2S_SAYS, "GPS_RESTS");
	case HD2S_MOTION: {
		if (!v->has_test) return NOT_THERE;
		long long g = (long long)a[0] * a[0] + (long long)a[1] * a[1] + (long long)a[2] * a[2];
		/* 256 = 1 g; a hand that shakes it gives more, nothing gives zero in all directions for long */
		return fresh(v->test.acc_ms) && g > 64 * 64 ? WORKS : silent(v->waited, HD2S_WAIT);
	}
	case HD2S_COMPASS:
		if (!v->has_test) return NOT_THERE;
		return v->test.sample && fresh(v->test.raw_ms) && (r[0] || r[1] || r[2]) ? WORKS : silent(v->waited, HD2S_WAIT);
	case HD2S_LIGHT:
		return v->has_check ? sensor(&c->sensor[0], v->waited) : NOT_THERE;
	case HD2S_NEAR:
		if (!v->has_check) return NOT_THERE;
		near_ = sensor(&c->sensor[1], v->waited);
		/* it answers; whether it notices something is only known when both were seen */
		return near_.state == HD2S_WORKS && v->near_seen != 3 ? say(HD2S_SAYS, c->sensor[1].raw ? "HC_TAKE_AWAY" : "HC_COVER_IT") : near_;
	case HD2S_BLUETOOTH:
		if (!v->has_check || !(c->have >> LEO_CH_BT & 1)) return NOT_THERE;
		if (c->bt_patch == LEO_BT_PATCH_FAILED) return FAILS;
		return !c->bt_power ? say(HD2S_SAYS, "GPS_IS_OFF") : c->bt_rx ? WORKS : silent(v->waited, HD2S_WAIT);
	case HD2S_GPU:
		if (!v->has_gl || !(v->gl.have >> LEO_HD2_GPU & 1)) return NOT_THERE;
		if (v->gl.gpu >= LEO_GL_DRAWS) return WORKS;
		return v->gl.gpu ? CHECKING : v->gl.gpu_backs ? FAILS : say(HD2S_SAYS, "GPS_IS_OFF");
	case HD2S_MEMORY:
		return v->has_memory && v->memory.total ? say(HD2S_SAYS, "HC_VALUES") : NOT_THERE;   /* sizes are no memory test */
	case HD2S_CARD:
		if (!v->has_check || !(c->have >> LEO_CH_CARD & 1)) return NOT_THERE;
		if (c->card_stopped) return FAILS;
		return c->card_failed ? say(HD2S_SAYS, "HC_CARD_ERRORS") : c->card_reads ? WORKS : UNTESTED;
	}
	return UNTESTED;
}
