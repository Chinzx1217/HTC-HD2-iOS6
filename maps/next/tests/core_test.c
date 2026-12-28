/* PC test of core.c: gcc -O1 -Wall -Wextra tests/core_test.c app/core.c -lm */
#include "../app/core.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int bad, all;
#define OK(c) do { all++; if (!(c)) { bad++; printf("line %d: %s\n", __LINE__, #c); } } while (0)
#define NEAR(a, b, e) OK(fabs((a) - (b)) <= (e))

int main(void) {
	/* places: the numbers of tile 17 for the Brandenburg Gate as the OSM wiki formula gives them */
	degrees d = { 52.5163, 13.3777 };
	spot s = spot_of(d);
	double n = pow(2, 17), la = d.lat * M_PI / 180;
	NEAR(s.x * n, (d.lon + 180) / 360 * n, 1e-6);
	NEAR(s.y * n, (1 - log(tan(la) + 1 / cos(la)) / M_PI) / 2 * n, 1e-6);
	for (double lat = -85; lat <= 85; lat += 2.5) for (double lon = -180; lon < 180; lon += 7.5) {
		degrees a = { lat, lon }, b = degrees_of(spot_of(a));
		NEAR(a.lat, b.lat, 1e-9); NEAR(a.lon, b.lon, 1e-9);
	}
	NEAR(metres_per_point(0, 0), 156543.03, 0.01);
	degrees p = { 52.5163, 13.3777 }, q = { 52.5251, 13.3695 };
	NEAR(metres_between(p, q), 1125, 10);

	/* a view: point <-> place, held places stay, limits */
	srand(1);
	for (int i = 0; i < 20000; i++) {
		view v = { { rand() / (double)RAND_MAX, rand() / (double)RAND_MAX }, 1 + 19.0 * rand() / RAND_MAX, 320, 372 };
		view_tidy(&v);
		OK(v.zoom >= ZOOM_MIN && v.zoom <= ZOOM_MAX && v.c.x >= 0 && v.c.x < 1);
		OK(view_spot(&v, 0, 0).y > -1e-9 && view_spot(&v, 0, v.h).y < 1 + 1e-9);
		double x = rand() % 320, y = rand() % 372, bx, by;
		spot at = view_spot(&v, x, y);
		view_point(&v, at, &bx, &by);
		NEAR(x, bx, 1e-4); NEAR(y, by, 1e-4);
		if (v.zoom > 4 && v.zoom < 17 && at.y > 0.2 && at.y < 0.8) {
			v.zoom += 1.3;
			view_hold(&v, at, x, y);
			view_point(&v, at, &bx, &by);
			NEAR(x, bx, 1e-3); NEAR(y, by, 1e-3);
		}
		int z = level_of(v.zoom);
		cover c = view_cover(&v, z, 0);
		spot a = view_spot(&v, 0.01, 0.01), b = view_spot(&v, 319.99, 371.99);
		double m = pow(2, z);
		OK(c.x0 <= a.x * m && c.x1 + 1 >= b.x * m && c.y0 <= a.y * m && c.y1 + 1 >= b.y * m);
		OK((c.x1 - c.x0 + 1) * (c.y1 - c.y0 + 1) <= 20);
	}
	view w = { { NAN, NAN }, NAN, 320, 372 };
	view_tidy(&w);
	OK(w.c.x == 0.5 && w.zoom >= ZOOM_MIN);
	/* the date line: a box from 179 to -179 is two degrees wide, not 358 */
	degrees l = { 10, 179 }, r = { 8, -179 };
	w.zoom = 5;
	view_fit(&w, spot_of(l), spot_of(r), 20, 16);
	OK(w.zoom > 6 && w.zoom < 8);
	NEAR(fabs(degrees_of(w.c).lon), 180, 1e-6);
	view_fit(&w, s, s, 20, 16);
	OK(w.zoom == 16);

	OK(level_of(3.49) == 3 && level_of(3.5) == 4 && level_of(25) == 19);
	OK(tile_wrap(-1, 3) == 7 && tile_wrap(8, 3) == 0 && tile_wrap(5, 3) == 5);
	int z, x, y;
	tile_of_key(tile_key(19, 524287, 524286), &z, &x, &y);
	OK(z == 19 && x == 524287 && y == 524286);

	/* the example of Google's description */
	degrees t[8];
	OK(polyline("_p~iF~ps|U_ulLnnqC_mqNvxq`@", t, 8) == 3);
	NEAR(t[0].lat, 38.5, 1e-9); NEAR(t[0].lon, -120.2, 1e-9); NEAR(t[2].lat, 43.252, 1e-9); NEAR(t[2].lon, -126.453, 1e-9);
	OK(polyline("_p~iF~ps|U_ulLnnqC_mqNvxq`@", t, 2) == 2 && polyline("_p~iF~ps|U_ulLnnqC_mqNvxq`@", NULL, 0) == 3);
	OK(polyline("", t, 8) == 0 && polyline("_p~iF~ps|U_ul", t, 8) == 1 && polyline("\x01\x02\xff", t, 8) == 0);
	for (int i = 0; i < 20000; i++) { char u[24]; int k = rand() % 23; for (int j = 0; j < k; j++) u[j] = (char)(1 + rand() % 255); u[k] = 0; OK(polyline(u, t, 8) <= 12); }

	char o[64];
	OK(url_word("a b/\xe4\xb8\xad&", o, sizeof o) == 20 && !strcmp(o, "a%20b%2F%E4%B8%AD%26"));
	OK(url_word("aaaa", o, 4) == -1 && url_word("aaa", o, 4) == 3);
	OK(url_tile("https://h/{z}/{x}/{y}.png", 3, 4, 2, o, sizeof o) && !strcmp(o, "https://h/3/4/2.png"));
	OK(!url_tile("https://h/{z}/{x}/{y}.png", 3, 4, 2, o, 12) && url_tile("h{q}{", 1, 2, 3, o, 12) && !strcmp(o, "h{q}{"));

	OK(fresh_for("HTTP/1.1 200 OK\r\nCache-Control: max-age=94460, stale-while-revalidate=604800\r\nAge: 75016\r\n", 9) == 19444);
	OK(fresh_for("HTTP/1.1 200 OK\r\ncache-control: Max-Age=5\r\nAge: 7\r\n", 9) == 0);
	OK(fresh_for("HTTP/1.1 200 OK\r\n", 9) == 9 && fresh_for("HTTP/1.1 200 OK\r\nCache-Control: no-cache, max-age=5\r\n", 9) == 0);
	OK(sizeof(keep_head) == 112);

	/* following a way: up, right, a short piece up, right, back beside itself 8 m off, and up again. Errors of a receiver up to 19 m, wandering */
	degrees corner[8] = { { 52.0, 13.0 }, { 52.004, 13.0 }, { 52.004, 13.006 }, { 52.0045, 13.006 }, { 52.0045, 13.02 }, { 52.00457, 13.02 }, { 52.00457, 13.01 }, { 52.01, 13.01 } };
	spot line[701], at[8];
	double cum[701], metres[8] = { 0 }, marks[8];
	for (int i = 0; i < 7; i++) for (int k = 0; k <= 100; k++) {
		degrees h = { corner[i].lat + (corner[i + 1].lat - corner[i].lat) * k / 100, corner[i].lon + (corner[i + 1].lon - corner[i].lon) * k / 100 };
		line[i * 100 + k] = spot_of(h);
	}
	for (int i = 0; i < 8; i++) { at[i] = spot_of(corner[i]); if (i < 7) metres[i] = metres_between(corner[i], corner[i + 1]); }
	way_lengths(line, 701, cum);
	way_marks(line, cum, 701, at, metres, 8, marks);
	for (int i = 0; i < 8; i++) { NEAR(marks[i], cum[i * 100], 1); if (i) NEAR(marks[i] - marks[i - 1], metres[i - 1], 1); }
	for (int run = 0; run < 1000; run++) {
		double offx = 0, offy = 0, far = run % 2 ? 0 : -1;
		int begin = run % 5 ? 0 : rand() % 500, now = 0, told = 0;       /* some press the button only on the way; -1 as after touching the arrow */
		if (begin >= 310 && (far < 0 || begin >= 380)) far = 0.9 * cum[begin];               /* where two pieces lie side by side it must be known roughly */
		for (int i = begin; i < 701; i += 1 + rand() % 3) {
			if (run % 7 == 0 && i % 100 > 30 && i % 100 < 80) continue;              /* no reception for a while */
			offy = fmax(-1.2e-4, fmin(1.2e-4, offy + (rand() % 201 - 100) * 3e-7));
			offx = fmax(-2e-4, fmin(2e-4, offx + (rand() % 201 - 100) * 5e-7));
			degrees h = degrees_of(line[i]);
			h.lat += offy;
			h.lon += offx;
			far = way_far(line, cum, 701, spot_of(h), 40, far);
			int s = way_step(marks, 8, far);
			if (s > now) now = s;
			if ((i < 400 || i > 640) && fabs(far - cum[i]) > 45 && !told++) printf("run %d begin %d point %d: %.0f instead of %.0f\n", run, begin, i, far, cum[i]);
			if (i < 400 || i > 640) { NEAR(far, cum[i], 45); OK(s >= way_step(marks, 8, cum[i] - 45) && s <= way_step(marks, 8, cum[i] + 45)); }
		}
		OK(now == 7 && far > cum[700] - 60);
	}
	degrees away = { 52.1, 13.0 };
	OK(way_far(line, cum, 701, spot_of(away), 40, 77) == 77 && way_far(line, cum, 701, spot_of(away), 40, -1) == -1);
	OK(way_step(marks, 8, -1) == 0 && way_step(marks, 8, 1e9) == 7 && way_step(marks, 1, 1e9) == 0);
	OK(way_far(line, cum, 1, line[0], 40, 5) == 5);
	printf("%d checks, %d wrong\n", all, bad);
	return bad != 0;
}
