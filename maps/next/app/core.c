/* core.c: see core.h */
#include "core.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define PI 3.14159265358979323846
#define EARTH 6378137.0
#define LAT_MAX 85.05112878

spot spot_of(degrees d) {
	double lat = d.lat > LAT_MAX ? LAT_MAX : d.lat < -LAT_MAX ? -LAT_MAX : d.lat, s = sin(lat * PI / 180);
	spot r = { d.lon / 360 + 0.5, 0.5 - log((1 + s) / (1 - s)) / (4 * PI) };
	return r;
}

degrees degrees_of(spot s) {
	double x = s.x - floor(s.x);
	degrees d = { atan(sinh(PI * (1 - 2 * s.y))) * 180 / PI, x * 360 - 180 };
	return d;
}

double world_size(double zoom) { return TILE * pow(2, zoom); }

double metres_per_point(double lat, double zoom) { return cos(lat * PI / 180) * 2 * PI * EARTH / world_size(zoom); }

double metres_between(degrees a, degrees b) {
	double la = a.lat * PI / 180, lb = b.lat * PI / 180, u = sin((lb - la) / 2), v = sin((b.lon - a.lon) * PI / 360);
	double h = u * u + cos(la) * cos(lb) * v * v;
	return 2 * 6371008.8 * asin(sqrt(h > 1 ? 1 : h));
}

void view_tidy(view *v) {
	double least = ZOOM_MIN;
	while (world_size(least) < v->h) least += 0.25;
	if (!(v->zoom >= least)) v->zoom = least;               /* also for what is no number */
	if (v->zoom > ZOOM_MAX) v->zoom = ZOOM_MAX;
	if (!isfinite(v->c.x) || !isfinite(v->c.y)) v->c.x = v->c.y = 0.5;
	v->c.x -= floor(v->c.x);
	double half = v->h / 2 / world_size(v->zoom);
	if (v->c.y < half) v->c.y = half;
	if (v->c.y > 1 - half) v->c.y = 1 - half;
}

void view_point(const view *v, spot s, double *x, double *y) {
	double size = world_size(v->zoom), dx = s.x - v->c.x;
	dx -= floor(dx + 0.5);
	*x = v->w / 2 + dx * size;
	*y = v->h / 2 + (s.y - v->c.y) * size;
}

spot view_spot(const view *v, double x, double y) {
	double size = world_size(v->zoom);
	spot s = { v->c.x + (x - v->w / 2) / size, v->c.y + (y - v->h / 2) / size };
	return s;
}

void view_hold(view *v, spot s, double x, double y) {
	double size = world_size(v->zoom);
	v->c.x = s.x - (x - v->w / 2) / size;
	v->c.y = s.y - (y - v->h / 2) / size;
	view_tidy(v);
}

void view_fit(view *v, spot lo, spot hi, double border, double most) {
	double w = hi.x - lo.x, h = hi.y - lo.y;
	if (w < 0) w += 1;                                      /* over the date line */
	double rw = v->w - 2 * border, rh = v->h - 2 * border;
	if (rw < 32) rw = 32;
	if (rh < 32) rh = 32;
	double a = w > 0 ? log2(rw / TILE / w) : 99, b = h > 0 ? log2(rh / TILE / h) : 99, z = a < b ? a : b;
	v->zoom = z > most ? most : z;
	v->c.x = lo.x + w / 2;
	v->c.y = lo.y + h / 2;
	view_tidy(v);
}

int level_of(double zoom) {
	int z = (int)floor(zoom + 0.5);
	return z < 0 ? 0 : z > (int)ZOOM_MAX ? (int)ZOOM_MAX : z;
}

cover view_cover(const view *v, int z, int more) {
	double n = pow(2, z), size = world_size(v->zoom);
	double l = v->c.x - v->w / 2 / size, r = v->c.x + v->w / 2 / size, t = v->c.y - v->h / 2 / size, b = v->c.y + v->h / 2 / size;
	cover c = { z, (int)floor(l * n) - more, (int)floor(t * n) - more, (int)ceil(r * n) - 1 + more, (int)ceil(b * n) - 1 + more };
	if (c.y0 < 0) c.y0 = 0;
	if (c.y1 > (int)n - 1) c.y1 = (int)n - 1;
	return c;
}

int tile_wrap(int x, int z) { int n = 1 << z; x %= n; return x < 0 ? x + n : x; }
uint64_t tile_key(int z, int x, int y) { return (uint64_t)z << 52 | (uint64_t)x << 26 | (uint64_t)y; }
void tile_of_key(uint64_t k, int *z, int *x, int *y) { *z = (int)(k >> 52); *x = (int)(k >> 26 & 0x3ffffff); *y = (int)(k & 0x3ffffff); }

int polyline(const char *p, degrees *to, int max) {
	int n = 0, v[2] = { 0, 0 };
	while (*p) {
		for (int i = 0; i < 2; i++) {
			unsigned r = 0;
			int shift = 0, c;
			do {
				c = *p ? *p++ - 63 : -1;
				if (c < 0 || c > 63 || shift > 30) return n;    /* cut off or no such text: what was read so far counts */
				r |= (unsigned)(c & 31) << shift;
				shift += 5;
			} while (c & 32);
			v[i] = (int)((unsigned)v[i] + (r & 1 ? ~(r >> 1) : r >> 1));
		}
		if (to && n < max) { to[n].lat = v[0] * 1e-5; to[n].lon = v[1] * 1e-5; }
		if (to && n >= max) return n;
		n++;
	}
	return n;
}

int url_word(const char *s, char *to, int room) {
	static const char hex[] = "0123456789ABCDEF";
	int n = 0;
	for (; *s; s++) {
		unsigned char c = (unsigned char)*s;
		int plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-._~", c);
		if (n + (plain ? 1 : 3) >= room) return -1;
		if (plain) to[n++] = (char)c;
		else { to[n++] = '%'; to[n++] = hex[c >> 4]; to[n++] = hex[c & 15]; }
	}
	if (n >= room) return -1;
	to[n] = 0;
	return n;
}

int url_tile(const char *form, int z, int x, int y, char *to, int room) {
	int n = 0;
	for (const char *p = form; *p;) {
		char d[16] = { 0 };
		if (p[0] == '{' && p[1] && p[2] == '}' && strchr("zxy", p[1])) {
			snprintf(d, sizeof d, "%d", p[1] == 'z' ? z : p[1] == 'x' ? x : y);
			p += 3;
		} else d[0] = *p++;
		int k = (int)strlen(d);
		if (n + k >= room) return 0;
		memcpy(to + n, d, (size_t)k);
		n += k;
	}
	if (n >= room) return 0;
	to[n] = 0;
	return 1;
}

int head_field(const char *head, const char *name, char *to, int room) {
	size_t n = strlen(name);
	for (const char *p = strstr(head, "\r\n"); p && p[2]; p = strstr(p + 2, "\r\n"))
		if (!strncasecmp(p + 2, name, n) && p[2 + n] == ':') {
			p += 3 + n;
			while (*p == ' ' || *p == '\t') p++;
			int k = (int)strcspn(p, "\r\n");
			if (k >= room) return 0;
			memcpy(to, p, (size_t)k);
			to[k] = 0;
			return 1;
		}
	return 0;
}

long fresh_for(const char *head, long no_words) {
	char s[400], a[40];
	if (!head_field(head, "Cache-Control", s, sizeof s)) return no_words;
	for (char *p = s; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
	if (strstr(s, "no-store") || strstr(s, "no-cache")) return 0;
	const char *m = strstr(s, "max-age=");
	if (!m) return no_words;
	long left = atol(m + 8);
	if (head_field(head, "Age", a, sizeof a)) left -= atol(a);      /* it was in a store on the way for so long */
	return left < 0 ? 0 : left;
}

static double metres_wide(spot s) { return 2 * PI * 6371008.8 / cosh(PI * (1 - 2 * s.y)); }      /* the whole world at this height of the map */

void way_lengths(const spot *line, int n, double *cum) {
	for (int i = 0; i < n; i++)
		cum[i] = i ? cum[i - 1] + hypot(line[i].x - line[i - 1].x, line[i].y - line[i - 1].y) * metres_wide(line[i]) : 0;
}

double way_far(const spot *line, const double *cum, int n, spot here, double off, double before) {
	double m = metres_wide(here), best = 1e300, far = before;
	for (int i = 1; i < n; i++) {
		double ux = line[i].x - line[i - 1].x, uy = line[i].y - line[i - 1].y, vx = here.x - line[i - 1].x, vy = here.y - line[i - 1].y;
		double q = ux * ux + uy * uy, t = q > 0 ? (ux * vx + uy * vy) / q : 0;
		t = t < 0 ? 0 : t > 1 ? 1 : t;
		double d = hypot(vx - t * ux, vy - t * uy) * m;
		if (d > off) continue;
		double at = cum[i - 1] + t * (cum[i] - cum[i - 1]), cost = d + (before >= 0 ? 0.1 * fabs(at - before) : 0);
		if (cost < best) { best = cost; far = at; }
	}
	return far;
}

void way_marks(const spot *line, const double *cum, int n, const spot *at, const double *metres, int steps, double *marks) {
	double next = 0;
	for (int i = 0, a = 0, b = 0; i < steps; i++) {         /* only the points around the place where the length of the step before says it is */
		while (a + 1 < n && cum[a + 1] < next - 500) a++;
		while (b < n && cum[b] < next + 500) b++;
		double m = i ? way_far(line + a, cum + a, (b < n ? b + 1 : n) - a, at[i], 30, next) : 0;
		marks[i] = i && m < marks[i - 1] ? marks[i - 1] : m;
		next = marks[i] + (metres[i] > 0 ? metres[i] : 0);
	}
}

int way_step(const double *marks, int steps, double far) {
	int i = 0;
	while (i + 1 < steps && far > marks[i] + 15) i++;
	return i;
}
