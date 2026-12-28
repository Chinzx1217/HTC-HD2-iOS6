/* leo-weather, the part without sockets: reads Apple's YQL question, asks open-meteo.com, writes the XML that
 * -[WeatherUpdater processDocument:] and -[WeatherValidator processDocument:] of iOS 6.1.6 read.
 * A value that is missing in the answer is never made up: that city is left out and the app says "Update failed". */
#include "core.h"
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FORECAST_HOST "api.open-meteo.com"
#define SEARCH_HOST "geocoding-api.open-meteo.com"
#define SITE "http://open-meteo.com/"
#define OWN_ID 1000000000u            /* our "woeid" = this + GeoNames id; Yahoo's numbers never got that far */
enum { MAX_CITIES = 24, DAYS = 6, HOURS = 12, MAX_FOUND = 10 };

/* ---- text ---- */
void text_add(struct text *t, const char *s, size_t n)
{
	if (t->bad) return;
	if (t->n + n + 1 > t->room) {
		size_t room = (t->n + n + 1) * 2 + 256;
		char *p = realloc(t->p, room);
		if (!p) { t->bad = 1; return; }
		t->p = p; t->room = room;
	}
	memcpy(t->p + t->n, s, n);
	t->n += n;
	t->p[t->n] = 0;
}
void text_str(struct text *t, const char *s) { text_add(t, s, strlen(s)); }
void text_fmt(struct text *t, const char *format, ...)
{
	char line[512];
	va_list a;
	va_start(a, format);
	int n = vsnprintf(line, sizeof line, format, a);
	va_end(a);
	if (n < 0 || (size_t)n >= sizeof line) t->bad = 1;
	else text_add(t, line, (size_t)n);
}
void text_free(struct text *t) { free(t->p); memset(t, 0, sizeof *t); }

/* ` name="value"` with everything escaped that an attribute cannot hold */
static void attribute(struct text *t, const char *name, const char *value)
{
	text_fmt(t, " %s=\"", name);
	for (const unsigned char *c = (const unsigned char *)value; *c; c++) {
		if (*c == '&') text_str(t, "&amp;");
		else if (*c == '<') text_str(t, "&lt;");
		else if (*c == '>') text_str(t, "&gt;");
		else if (*c == '"') text_str(t, "&quot;");
		else if (*c >= 32) text_add(t, (const char *)c, 1);
	}
	text_str(t, "\"");
}

/* ---- JSON: a flat list of values, each knows where it ends ---- */
struct value { char kind; const char *s; int n, next; };      /* { [ " 0 ; s,n = the text; next = index behind it */
struct json { struct value *v; int n, room; const char *p, *end; };

static int json_new(struct json *j, char kind)
{
	if (j->n == j->room) {
		int room = j->room ? j->room * 2 : 1024;
		struct value *v = realloc(j->v, (size_t)room * sizeof *v);
		if (!v) return -1;
		j->v = v; j->room = room;
	}
	j->v[j->n] = (struct value){ kind, j->p, 0, 0 };
	return j->n++;
}
static void json_space(struct json *j)
{
	while (j->p < j->end && (*j->p == ' ' || *j->p == '\n' || *j->p == '\r' || *j->p == '\t')) j->p++;
}
static int json_value(struct json *j, int depth)
{
	json_space(j);
	if (j->p >= j->end || depth > 12) return 0;
	char c = *j->p;
	int me = json_new(j, c == '{' || c == '[' || c == '"' ? c : '0');
	if (me < 0) return 0;
	if (c == '{' || c == '[') {
		char close = c == '{' ? '}' : ']';
		j->p++;
		json_space(j);
		if (j->p < j->end && *j->p == close) j->p++;
		else for (;;) {
			if (c == '{') {
				json_space(j);
				if (j->p >= j->end || *j->p != '"' || !json_value(j, depth + 1)) return 0;
				json_space(j);
				if (j->p >= j->end || *j->p++ != ':') return 0;
			}
			if (!json_value(j, depth + 1)) return 0;
			json_space(j);
			if (j->p >= j->end) return 0;
			char x = *j->p++;
			if (x == close) break;
			if (x != ',') return 0;
		}
	} else if (c == '"') {
		const char *s = ++j->p;
		while (j->p < j->end && *j->p != '"') j->p += *j->p == '\\' ? 2 : 1;
		if (j->p >= j->end) return 0;
		j->v[me].s = s;
		j->v[me].n = (int)(j->p++ - s);
	} else {
		const char *s = j->p;
		while (j->p < j->end && ((*j->p >= '0' && *j->p <= '9') || (*j->p >= 'a' && *j->p <= 'z') || strchr("+-.E", *j->p))) j->p++;
		if (j->p == s) return 0;
		j->v[me].n = (int)(j->p - s);
	}
	j->v[me].next = j->n;
	return 1;
}
static int json_read(struct json *j, const char *s, size_t n)
{
	memset(j, 0, sizeof *j);
	j->p = s; j->end = s + n;
	if (!json_value(j, 0)) return 0;
	json_space(j);
	return j->p == j->end;
}
/* member of an object, -1 = not there */
static int member(const struct json *j, int at, const char *name)
{
	if (at < 0 || j->v[at].kind != '{') return -1;
	size_t n = strlen(name);
	for (int k = at + 1; k < j->v[at].next; k = j->v[k + 1].next)
		if ((size_t)j->v[k].n == n && !memcmp(j->v[k].s, name, n)) return k + 1;
	return -1;
}
static int item(const struct json *j, int at, int index)
{
	if (at < 0 || j->v[at].kind != '[') return -1;
	for (int k = at + 1; k < j->v[at].next; k = j->v[k].next) if (!index--) return k;
	return -1;
}
/* -> 1 when it is a number ("null" is none) */
static int number(const struct json *j, int at, double *out)
{
	char s[40], *end;
	if (at < 0 || j->v[at].kind != '0' || j->v[at].n >= (int)sizeof s) return 0;
	memcpy(s, j->v[at].s, (size_t)j->v[at].n);
	s[j->v[at].n] = 0;
	if (!strchr("-0123456789", s[0])) return 0;
	*out = strtod(s, &end);
	return !*end && isfinite(*out);
}
static void utf8(char *out, size_t *n, size_t room, unsigned c)
{
	unsigned char b[4];
	size_t k;
	if (c < 0x80) { b[0] = (unsigned char)c; k = 1; }
	else if (c < 0x800) { b[0] = 0xC0 | c >> 6; b[1] = 0x80 | (c & 63); k = 2; }
	else if (c < 0x10000) { b[0] = 0xE0 | c >> 12; b[1] = 0x80 | (c >> 6 & 63); b[2] = 0x80 | (c & 63); k = 3; }
	else { b[0] = 0xF0 | (c >> 18 & 7); b[1] = 0x80 | (c >> 12 & 63); b[2] = 0x80 | (c >> 6 & 63); b[3] = 0x80 | (c & 63); k = 4; }
	if (*n + k < room) { memcpy(out + *n, b, k); *n += k; }
}
static int hex4(const char *s, const char *end, unsigned *c)
{
	if (end - s < 4) return 0;
	*c = 0;
	for (int i = 0; i < 4; i++) {
		int h = s[i] >= '0' && s[i] <= '9' ? s[i] - '0' : (s[i] | 32) >= 'a' && (s[i] | 32) <= 'f' ? (s[i] | 32) - 'a' + 10 : -1;
		if (h < 0) return 0;
		*c = *c << 4 | (unsigned)h;
	}
	return 1;
}
/* a string without its escapes; "" when it is no string */
static void string(const struct json *j, int at, char *out, size_t room)
{
	size_t n = 0;
	out[0] = 0;
	if (at < 0 || j->v[at].kind != '"') return;
	const char *s = j->v[at].s, *end = s + j->v[at].n;
	while (s < end) {
		unsigned c = (unsigned char)*s++;
		if (c == '\\' && s < end) {
			c = (unsigned char)*s++;
			if (c == 'u') {
				unsigned low;
				if (!hex4(s, end, &c)) break;
				s += 4;
				if (c >= 0xD800 && c < 0xDC00 && end - s >= 6 && s[0] == '\\' && s[1] == 'u' && hex4(s + 2, end, &low) && low >= 0xDC00 && low < 0xE000) {
					c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
					s += 6;
				}
				if (c >= 0xD800 && c < 0xE000) continue;
			} else if (strchr("nrtbf", (int)c)) c = ' ';
			utf8(out, &n, room, c);
		} else {
			size_t k = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;      /* never cut a character in two */
			if (n + k >= room || (size_t)(end - s) + 1 < k) break;
			memcpy(out + n, s - 1, k);
			n += k; s += k - 1;
		}
	}
	out[n] = 0;
}

/* ---- the list of cities: header "LWC1", cities, woeids, aliases, bytes of names; little endian, all sorted ---- */
struct lists { const unsigned char *city, *woeid, *alias; const char *names; uint32_t cities, woeids, aliases, bytes; };

static uint32_t u32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static int s16(const unsigned char *p) { return (int16_t)(p[0] | p[1] << 8); }
static int lists(const struct leo_weather *w, struct lists *l)
{
	memset(l, 0, sizeof *l);
	if (!w->data || w->data_length < 20 || memcmp(w->data, "LWC1", 4)) return 0;
	uint64_t c = u32(w->data + 4), i = u32(w->data + 8), a = u32(w->data + 12), b = u32(w->data + 16);
	if (20 + (c + i + a) * 8 + b != w->data_length) return 0;
	l->cities = (uint32_t)c; l->woeids = (uint32_t)i; l->aliases = (uint32_t)a; l->bytes = (uint32_t)b;
	l->city = w->data + 20; l->woeid = l->city + c * 8; l->alias = l->woeid + i * 8; l->names = (const char *)l->alias + a * 8;
	return 1;
}
static uint32_t from_woeid(const struct lists *l, uint32_t woeid)
{
	uint32_t a = 0, b = l->woeids;
	while (a < b) {
		uint32_t m = (a + b) / 2, x = u32(l->woeid + 8 * m);
		if (x == woeid) return u32(l->woeid + 8 * m + 4);
		if (x < woeid) a = m + 1; else b = m;
	}
	return 0;
}
static uint32_t nearest(const struct lists *l, double lat, double lon)
{
	uint32_t best = 0;
	double least = 1e9, k = cos(lat * M_PI / 180);
	for (uint32_t i = 0; i < l->cities; i++) {
		const unsigned char *c = l->city + 8 * i;
		double y = s16(c + 4) / 100.0 - lat, x = fabs(s16(c + 6) / 100.0 - lon);
		if (x > 180) x = 360 - x;
		x *= k;
		if (x * x + y * y < least) { least = x * x + y * y; best = u32(c); }
	}
	return best;
}
static int alias(const struct lists *l, const char *name, uint32_t *ids, int room)
{
	int n = 0;
	uint32_t a = 0, b = l->aliases;
	#define NAME(i) (u32(l->alias + 8 * (i)) < l->bytes ? l->names + u32(l->alias + 8 * (i)) : "")
	if (!l->bytes || l->names[l->bytes - 1]) return 0;
	while (a < b) { uint32_t m = (a + b) / 2; if (strcmp(NAME(m), name) < 0) a = m + 1; else b = m; }
	for (; a < l->aliases && n < room && !strcmp(NAME(a), name); a++) ids[n++] = u32(l->alias + 8 * a + 4);
	return n;
	#undef NAME
}

/* ---- the question ---- */
static char *decode(const char *s, size_t n)
{
	char *out = malloc(n + 1);
	size_t k = 0;
	if (!out) return NULL;
	for (size_t i = 0; i < n; i++) {
		unsigned c = (unsigned char)s[i], h;
		char four[5] = "00";
		if (c == '%' && i + 2 < n && (four[2] = s[i + 1], four[3] = s[i + 2], hex4(four, four + 4, &h))) { c = h; i += 2; }
		if (!c) c = ' ';
		out[k++] = (char)c;
	}
	out[k] = 0;
	return out;
}
static char *parameter(const char *query, const char *name)
{
	size_t n = strlen(name);
	for (const char *p = query; p; p = strchr(p, '&') ? strchr(p, '&') + 1 : NULL)
		if (!strncmp(p, name, n) && p[n] == '=') return decode(p + n + 1, strcspn(p + n + 1, "&"));
	return NULL;
}
static void encode(struct text *t, const char *s)
{
	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;
		if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || c == '-' || c == '.' || c == '_') text_add(t, s, 1);
		else text_fmt(t, "%%%02X", c);
	}
}
/* the language the phone runs in, as open-meteo.com knows it: two letters */
static void language(const char *yql, char out[4])
{
	const char *p = strstr(yql, "lang='");
	strcpy(out, "en");
	if (p && p[6] >= 'a' && p[6] <= 'z' && p[7] >= 'a' && p[7] <= 'z' && !((p[8] | 32) >= 'a' && (p[8] | 32) <= 'z')) { out[0] = p[6]; out[1] = p[7]; }
	if (!strcmp(out, "nb") || !strcmp(out, "nn")) strcpy(out, "no");
}

/* ---- places ---- */
struct place { char id[24], name[160], country[96], code[8], state[96]; double lat, lon; uint32_t geo; int populated; };

static int place_from(const struct json *j, int at, struct place *p)
{
	double id;
	char kind[16];
	memset(p, 0, sizeof *p);
	if (!number(j, member(j, at, "id"), &id) || id < 1 || id >= 1e9 || !number(j, member(j, at, "latitude"), &p->lat) || !number(j, member(j, at, "longitude"), &p->lon) ||
	    fabs(p->lat) > 90 || fabs(p->lon) > 180) return 0;
	p->geo = (uint32_t)id;
	snprintf(p->id, sizeof p->id, "%u", OWN_ID + p->geo);
	string(j, member(j, at, "name"), p->name, sizeof p->name);
	string(j, member(j, at, "country"), p->country, sizeof p->country);
	string(j, member(j, at, "country_code"), p->code, sizeof p->code);
	string(j, member(j, at, "admin1"), p->state, sizeof p->state);
	string(j, member(j, at, "feature_code"), kind, sizeof kind);
	p->populated = !strncmp(kind, "PPL", 3);
	return p->name[0] != 0;
}
/* 1 = found, 0 = no such place, -1 = no network */
static int place_by_id(const struct leo_weather *w, uint32_t geo, const char *lang, struct place *p)
{
	char path[80], *body = NULL;
	size_t n = 0;
	struct json j = { 0 };
	snprintf(path, sizeof path, "/v1/get?id=%u&language=%s", geo, lang);
	int status = w->fetch(w->context, SEARCH_HOST, path, &body, &n);
	int ok = status == 200 && json_read(&j, body, n) && place_from(&j, 0, p);
	if (status == 200 && !ok) leo_note("city not readable", "", 0);
	free(j.v);
	free(body);
	return ok ? 1 : status ? 0 : -1;
}

/* ---- weather ---- */
/* WMO weather code -> Yahoo's condition code, which picks Apple's pictures */
static int condition(int wmo, int day)
{
	switch (wmo) {
	case 0: return day ? 32 : 31;
	case 1: return day ? 34 : 33;
	case 2: return day ? 30 : 29;
	case 3: return 26;
	case 45: case 48: return 20;
	case 51: case 53: case 55: return 9;
	case 56: case 57: return 8;
	case 61: return 11;
	case 63: case 65: return 12;
	case 66: case 67: return 10;
	case 71: return 14;
	case 73: return 16;
	case 75: return 41;
	case 77: return 13;
	case 80: return 40;
	case 81: case 82: return 12;
	case 85: return 46;
	case 86: return 43;
	case 95: case 96: return 4;
	case 97: case 99: return 3;
	}
	return 3200;                          /* "not available", -[City bigIcon] knows it */
}
static int whole(double x) { return (int)floor(x + 0.5); }

/* "2026-12-24T19:45" -> parts */
static int moment(const struct json *j, int at, int *y, int *m, int *d, int *hour, int *minute)
{
	char s[24];
	int v[5] = { 0 };                     /* the callers may give the same address for parts they do not need */
	string(j, at, s, sizeof s);
	int n = sscanf(s, "%4d-%2d-%2dT%2d:%2d", v, v + 1, v + 2, v + 3, v + 4);
	*y = v[0]; *m = v[1]; *d = v[2]; *hour = v[3]; *minute = v[4];
	return (n == 3 || n == 5) && v[1] >= 1 && v[1] <= 12 && v[2] >= 1 && v[2] <= 31 && v[3] >= 0 && v[3] < 24 && v[4] >= 0 && v[4] < 60;
}
static int days_since_1970(int y, int m, int d)
{
	y -= m <= 2;
	int era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
/* Yahoo's moon: phase 0 new .. 4 full .. 7, and the lit part in percent */
static void moon(double day, int *phase, int *lit)
{
	double age = fmod(day - 10962.7597, 29.530588853) / 29.530588853;      /* new moon of 2000-01-06 18:14 UTC */
	if (age < 0) age += 1;
	*lit = whole((1 - cos(2 * M_PI * age)) * 50);
	*phase = whole(age * 8) % 8;
	if (*phase == 0 && *lit > 4) *phase = age < 0.5 ? 1 : 7;
	if (*phase == 4 && *lit < 96) *phase = age < 0.5 ? 3 : 5;
}

/* both <location> elements of one city; 0 = something is missing, nothing written */
static int city_xml(const struct json *j, int at, const struct place *p, struct text *now, struct text *hours)
{
	double temp, code, day, offset, light, wind = 0, chill;
	int y, m, d, hh, mm, r[2], s[2], phase, lit, x, unused;
	struct text a = { 0 }, b = { 0 };
	int current = member(j, at, "current"), daily = member(j, at, "daily"), hourly = member(j, at, "hourly");

	if (!number(j, member(j, at, "utc_offset_seconds"), &offset) || !moment(j, member(j, current, "time"), &y, &m, &d, &hh, &mm) ||
	    !number(j, member(j, current, "temperature_2m"), &temp) || !number(j, member(j, current, "weather_code"), &code) ||
	    !number(j, member(j, current, "is_day"), &day) || !number(j, item(j, member(j, daily, "daylight_duration"), 0), &light) ||
	    !moment(j, item(j, member(j, daily, "sunrise"), 0), &x, &x, &x, &r[0], &r[1]) ||
	    !moment(j, item(j, member(j, daily, "sunset"), 0), &x, &x, &x, &s[0], &s[1])) return 0;
	number(j, member(j, current, "wind_speed_10m"), &wind);
	if (!number(j, member(j, current, "apparent_temperature"), &chill)) chill = temp;
	if (light >= 86340) { r[0] = r[1] = 0; s[0] = 23; s[1] = 59; }          /* the sun does not set */
	if (light < 60) r[0] = r[1] = s[0] = s[1] = 0;                          /* or does not rise */
	moon(days_since_1970(y, m, d) + (hh * 60 + mm) / 1440.0 - offset / 86400, &phase, &lit);

	text_str(&a, "<location");
	attribute(&a, "woeid", p->id);
	attribute(&a, "locationID", p->id);
	attribute(&a, "city", p->name);
	attribute(&a, "country", p->country);
	attribute(&a, "state", p->state);
	text_fmt(&a, " latitude=\"%.6f\" longitude=\"%.6f\"><currently temp=\"%d\" time24=\"%02d:%02d\" timezone=\"GMT%+d\""
	         " sunrise24=\"%02d:%02d\" sunset24=\"%02d:%02d\" moonphase=\"%d\" moonfacevisible=\"%d\" windSpeed=\"%d\" windChill=\"%d\" heatIndex=\"%d\">"
	         "<condition code=\"%d\"/></currently><forecast>",
	         p->lat, p->lon, whole(temp), hh, mm, (int)(offset / 3600), r[0], r[1], s[0], s[1], phase, lit, whole(wind), whole(chill), whole(chill),
	         condition((int)code, day != 0));
	for (int i = 0; i < DAYS; i++) {
		double high, low, pop = 0;
		if (!moment(j, item(j, member(j, daily, "time"), i), &y, &m, &d, &unused, &unused) || !number(j, item(j, member(j, daily, "weather_code"), i), &code) ||
		    !number(j, item(j, member(j, daily, "temperature_2m_max"), i), &high) || !number(j, item(j, member(j, daily, "temperature_2m_min"), i), &low)) goto missing;
		number(j, item(j, member(j, daily, "precipitation_probability_max"), i), &pop);
		text_fmt(&a, "<day dayOfWeek=\"%d\" poP=\"%d\"><temp high=\"%d\" low=\"%d\"/><condition code=\"%d\"/></day>",
		         (days_since_1970(y, m, d) + 4) % 7 + 1, whole(pop), whole(high), whole(low), condition((int)code, 1));
	}
	/* inside <forecast>: Apple looks nowhere else, and a city without this link is saved without its weather */
	text_str(&a, "<extended_forecast_url>" SITE "</extended_forecast_url></forecast></location>");

	text_str(&b, "<location");
	attribute(&b, "woeid", p->id);
	text_str(&b, "><hourlyforecast>");
	/* the list begins with the hour that runs now. The app shows the ones after it, as Yahoo gave them; only at 23 h it
	 * needs this one too, because its parser takes everything up to "23:00" for today. */
	for (int i = hh == 23 ? 0 : 1, n = 0; n < HOURS; i++, n++) {
		double pop = 0;
		int h;
		if (!moment(j, item(j, member(j, hourly, "time"), i), &x, &x, &x, &h, &unused) || !number(j, item(j, member(j, hourly, "temperature_2m"), i), &temp) ||
		    !number(j, item(j, member(j, hourly, "weather_code"), i), &code) || !number(j, item(j, member(j, hourly, "is_day"), i), &day)) goto missing;
		number(j, item(j, member(j, hourly, "precipitation_probability"), i), &pop);
		text_fmt(&b, "<hour time24=\"%02d:00\"><condition code=\"%d\" poP=\"%d\" temp=\"%d\"/></hour>", h, condition((int)code, day != 0), whole(pop), whole(temp));
	}
	text_str(&b, "</hourlyforecast></location>");
	if (a.bad || b.bad) goto missing;
	text_add(now, a.p, a.n);
	text_add(hours, b.p, b.n);
	text_free(&a);
	text_free(&b);
	return 1;
missing:
	text_free(&a);
	text_free(&b);
	return 0;
}

static int forecast(const struct leo_weather *w, const struct place *p, int n, struct text *out)
{
	struct text path = { 0 }, now = { 0 }, hours = { 0 };
	struct json j = { 0 };
	char *body = NULL;
	size_t length = 0;
	int status = 200;
	if (n) {
		/* two decimals, about a kilometre: finer than the forecast is, and nobody has to know more */
		text_str(&path, "/v1/forecast?latitude=");
		for (int i = 0; i < n; i++) text_fmt(&path, "%s%.2f", i ? "," : "", p[i].lat);
		text_str(&path, "&longitude=");
		for (int i = 0; i < n; i++) text_fmt(&path, "%s%.2f", i ? "," : "", p[i].lon);
		text_fmt(&path, "&current=temperature_2m,apparent_temperature,weather_code,is_day,wind_speed_10m"
		         "&hourly=temperature_2m,weather_code,precipitation_probability,is_day&forecast_hours=%d", HOURS + 1);
		text_fmt(&path, "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,daylight_duration,precipitation_probability_max"
		         "&forecast_days=%d&timezone=auto", DAYS);
		status = path.bad ? 0 : w->fetch(w->context, FORECAST_HOST, path.p, &body, &length);
		if (status == 200 && json_read(&j, body, length))
			for (int i = 0; i < n; i++) {
				if (!city_xml(&j, j.v[0].kind == '[' ? item(&j, 0, i) : i ? -1 : 0, p + i, &now, &hours)) leo_note("value missing, city", "", i + 1);
			}
		else if (status == 200) leo_note("weather not readable", "", (int)length);
	}
	if (status && !now.n) text_str(out, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<query><results/></query>\n");      /* the app calls that a failed update */
	else if (status) {
		/* two of each because Apple asks two questions at once: the weather, and the hours */
		text_str(out, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<query><meta>"
		         "<first><weather><yahoo_mobile_url>" SITE "</yahoo_mobile_url><twc_mobile_url>" SITE "</twc_mobile_url><units tempUnits=\"C\" distanceUnits=\"KM\"/></weather></first>"
		         "<second><weather><units tempUnits=\"C\"/></weather></second>"
		         "</meta><results><results>");
		text_add(out, now.p, now.n);
		text_str(out, "</results><results>");
		text_add(out, hours.p, hours.n);
		text_str(out, "</results></results></query>\n");
		out->bad |= now.bad | hours.bad;
	}
	text_free(&path); text_free(&now); text_free(&hours);
	free(j.v);
	free(body);
	return status != 0 && !out->bad;
}

static const char *us_state(const char *name)
{
	static const char *const list[] = { "Alabama\0AL", "Alaska\0AK", "Arizona\0AZ", "Arkansas\0AR", "California\0CA", "Colorado\0CO", "Connecticut\0CT",
		"Delaware\0DE", "Washington, D.C.\0DC", "District of Columbia\0DC", "Florida\0FL", "Georgia\0GA", "Hawaii\0HI", "Idaho\0ID", "Illinois\0IL",
		"Indiana\0IN", "Iowa\0IA", "Kansas\0KS", "Kentucky\0KY", "Louisiana\0LA", "Maine\0ME", "Maryland\0MD", "Massachusetts\0MA", "Michigan\0MI",
		"Minnesota\0MN", "Mississippi\0MS", "Missouri\0MO", "Montana\0MT", "Nebraska\0NE", "Nevada\0NV", "New Hampshire\0NH", "New Jersey\0NJ",
		"New Mexico\0NM", "New York\0NY", "North Carolina\0NC", "North Dakota\0ND", "Ohio\0OH", "Oklahoma\0OK", "Oregon\0OR", "Pennsylvania\0PA",
		"Rhode Island\0RI", "South Carolina\0SC", "South Dakota\0SD", "Tennessee\0TN", "Texas\0TX", "Utah\0UT", "Vermont\0VT", "Virginia\0VA",
		"Washington\0WA", "West Virginia\0WV", "Wisconsin\0WI", "Wyoming\0WY" };
	for (size_t i = 0; i < sizeof list / sizeof *list; i++) if (!strcmp(list[i], name)) return list[i] + strlen(list[i]) + 1;
	return name;
}

static int search(const struct leo_weather *w, const struct lists *l, const char *name, const char *lang, struct text *out)
{
	struct place found[MAX_FOUND], p;
	uint32_t ids[4];
	struct text path = { 0 };
	struct json j = { 0 };
	char *body = NULL;
	size_t length = 0;
	int n = 0, status = 200, only = 0;

	/* names in Chinese and Japanese writing: open-meteo.com knows few of them, GeoNames' own list has them */
	for (int i = 0, k = alias(l, name, ids, 4); i < k; i++) {
		int r = place_by_id(w, ids[i], lang, &found[n]);
		if (r < 0) return 0;
		n += r;
	}
	if (*name) {
		text_str(&path, "/v1/search?count=10&format=json&language=");
		text_str(&path, lang);
		text_str(&path, "&name=");
		encode(&path, name);
		status = path.bad ? 0 : w->fetch(w->context, SEARCH_HOST, path.p, &body, &length);
	}
	if (!status && !n) { text_free(&path); return 0; }
	if (status == 200 && body && json_read(&j, body, length)) {
		int list = member(&j, 0, "results");
		for (int pass = 0; pass < 2 && !only; pass++)                     /* towns; parks and airports only when there is no town */
			for (int i = 0, at; n < MAX_FOUND && (at = item(&j, list, i)) >= 0; i++) {
				int twice = 0;
				if (!place_from(&j, at, &p) || p.populated == pass) continue;
				for (int k = 0; k < n; k++) twice |= found[k].geo == p.geo;
				if (!twice) found[n++] = p;
				only = 1;
			}
	} else if (status == 200) leo_note("search not readable", "", (int)length);
	text_str(out, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<query><results>");
	for (int i = 0; i < n; i++) {
		text_str(out, "<location");
		attribute(out, "city", found[i].name);
		attribute(out, "country", found[i].country);
		attribute(out, "countryAbbr", found[i].code);
		attribute(out, "state", found[i].state);
		attribute(out, "stateAbbr", strcmp(found[i].code, "US") ? found[i].state : us_state(found[i].state));
		attribute(out, "locationID", found[i].id);
		attribute(out, "woeid", found[i].id);
		text_str(out, "/>");
	}
	text_str(out, "</results></query>\n");
	text_free(&path);
	free(j.v);
	free(body);
	return !out->bad;
}

int leo_weather_answer(const struct leo_weather *w, const char *query, struct text *out)
{
	struct lists l;
	char *yql = parameter(query, "q"), lang[4];
	int result = 0, n = 0, lost = 0;
	if (!yql) return 0;
	lists(w, &l);
	language(yql, lang);
	const char *from = strstr(yql, "partner.weather.forecasts where ("), *p;
	if (!from) {
		if (strstr(yql, "partner.weather.locations") && (p = strstr(yql, "query=\""))) {
			char *name = strdup(p + 7), *end = name ? strrchr(name, '"') : NULL;
			if (end) {
				*end = 0;
				while (*name == ' ') memmove(name, name + 1, strlen(name));
				for (end = name + strlen(name); end > name && end[-1] == ' '; ) *--end = 0;
				result = search(w, &l, name, lang, out);
			}
			free(name);
		}
	} else {
		struct place *place = calloc(MAX_CITIES, sizeof *place);
		const char *end = strstr(from, "unit='c'");
		double lat, lon;
		if (!end) end = from + strlen(from);
		if (place && (p = strstr(from, "(lat=")) && p < end && sscanf(p, "(lat=%lf and lon=%lf", &lat, &lon) == 2 && fabs(lat) <= 90 && fabs(lon) <= 180) {
			/* where the phone is: the name of the nearest town from our own list, the weather of the place itself */
			uint32_t geo = nearest(&l, lat, lon);
			int r = geo ? place_by_id(w, geo, lang, place) : 0;
			if (r < 1) snprintf(place->name, sizeof place->name, "%.1f, %.1f", lat, lon);
			if (!geo || r < 1) snprintf(place->id, sizeof place->id, "%u", OWN_ID);
			place->lat = lat;
			place->lon = lon;
			lost = r < 0;
			n = 1;
		} else if (place) {
			for (p = from; !lost && n < MAX_CITIES && (p = strstr(p, "woeid=")) && p < end; ) {
				p += 6;
				char id[24];
				size_t k = strspn(p, "0123456789");
				if (!k || k > 10) continue;
				memcpy(id, p, k);
				id[k] = 0;
				unsigned long long number = strtoull(id, NULL, 10);
				uint32_t geo = number > OWN_ID && number < 2ull * OWN_ID ? (uint32_t)(number - OWN_ID) : number < OWN_ID ? from_woeid(&l, (uint32_t)number) : 0;
				int r = geo ? place_by_id(w, geo, lang, place + n) : 0;
				if (!geo) leo_note("city unknown, digits", "", (int)k);
				lost = r < 0;
				if (r < 1) continue;
				strcpy(place[n].id, id);              /* the app looks for the number it asked with */
				n++;
			}
		}
		if (place && !lost) result = forecast(w, place, n, out);
		free(place);
	}
	free(yql);
	return result;
}
