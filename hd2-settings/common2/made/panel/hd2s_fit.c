#include "hd2s_fit.h"
#include <math.h>
#include <string.h>

static double dot(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static double far_(const double *a, const double *b) { double d[3] = { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; return sqrt(dot(d, d)); }
#define COS_20 0.93969262078590838
#define COS_5 0.99619469809174555
#define COS_35 0.81915204428899179

/* ---- collecting ---- */
enum hd2s_say hd2s_feed(struct hd2s_run *run, const struct leo_test_state *t, long long now, int *fresh)
{
	double g[3], r[3], l;
	int i, same;
	*fresh = 0;
	if (!t->sample || t->raw_ms < 0 || t->acc_ms < 0 || t->raw_ms > 250 || t->acc_ms > 250 || t->direction != 1) {
		run->n = 0;
		return now - run->last > 2000 ? HD2S_NO_VALUES : HD2S_MOVES;
	}
	if (t->sample == run->sample) return run->taken ? HD2S_NEXT : run->n ? HD2S_STAY : HD2S_MOVES;
	run->sample = t->sample;
	run->last = now;
	for (i = 0; i < 3; ++i) { g[i] = t->acc[i]; r[i] = t->raw[i]; }
	for (i = 0; i < 3; ++i) if (r[i] >= 110 || r[i] <= -110) { run->n = 0; return HD2S_NEAR_METAL; }
	l = sqrt(dot(g, g));
	if (l <= 225 || l >= 290) { run->n = 0; return HD2S_MOVES; }
	for (i = 0; i < 3; ++i) g[i] /= l;
	same = run->n && !memcmp(run->dac, t->dac, sizeof run->dac) && dot(g, run->first_g) > COS_5 && far_(r, run->first_r) < 6;
	if (!same) {
		memcpy(run->first_g, g, sizeof g);
		memcpy(run->first_r, r, sizeof r);
		memcpy(run->dac, t->dac, sizeof run->dac);
		memset(run->sum_g, 0, sizeof run->sum_g);
		memset(run->sum_r, 0, sizeof run->sum_r);
		run->n = run->taken = 0;
		run->since = now;
	}
	for (i = 0; i < 3; ++i) { run->sum_g[i] += g[i]; run->sum_r[i] += r[i]; }
	++run->n;
	if (run->taken) return HD2S_NEXT;
	if (now - run->since < HD2S_STILL_MS || run->n < 4) return HD2S_STAY;
	run->taken = 1;
	l = sqrt(dot(run->sum_g, run->sum_g));
	for (i = 0; i < 3; ++i) { g[i] = run->sum_g[i] / l; r[i] = run->sum_r[i] / run->n; }
	for (i = 0; i < run->count; ++i)                                /* like one that is there already */
		if (dot(g, run->hold[i].g) >= COS_20 && far_(r, run->hold[i].r) <= 14 && !memcmp(run->dac, run->hold[i].dac, sizeof run->dac)) return HD2S_NEXT;
	if (run->count == HD2S_HOLDS) return HD2S_NEXT;
	struct hd2s_hold *h = &run->hold[run->count++];
	memcpy(h->g, g, sizeof g);
	memcpy(h->r, r, sizeof r);
	memcpy(h->dac, run->dac, sizeof h->dac);
	static const signed char axis[HD2S_SIDES][2] = { { 2, -1 }, { 2, 1 }, { 1, -1 }, { 1, 1 }, { 0, -1 }, { 0, 1 } };
	for (i = 0; i < HD2S_SIDES; ++i) if (g[axis[i][0]] * axis[i][1] > COS_35) run->sides |= 1 << i;
	*fresh = 1;
	return HD2S_NEXT;
}

int hd2s_side(const struct hd2s_run *run)
{
	int i;
	for (i = 0; i < HD2S_SIDES; ++i) if (!(run->sides >> i & 1)) return i;
	return HD2S_SIDES;
}
int hd2s_ready(const struct hd2s_run *run) { return run->count >= HD2S_WANTED && hd2s_side(run) == HD2S_SIDES; }

/* ---- the fit ---- */
struct fit { double misfit, bias[3], strength; int map; };

/* 5 linear equations with pivots; 0 = no single answer */
static int solve5(double m[5][6], double *x)
{
	int c, i, k;
	double top = 0;
	for (i = 0; i < 5; ++i) if (fabs(m[i][i]) > top) top = fabs(m[i][i]);
	for (c = 0; c < 5; ++c) {
		int p = c;
		for (i = c + 1; i < 5; ++i) if (fabs(m[i][c]) > fabs(m[p][c])) p = i;
		if (fabs(m[p][c]) <= top * 1e-12) return 0;
		for (k = 0; k < 6; ++k) { double t = m[c][k]; m[c][k] = m[p][k]; m[p][k] = t; }
		for (i = 0; i < 5; ++i) if (i != c) {
			double f = m[i][c] / m[c][c];
			for (k = c; k < 6; ++k) m[i][k] -= f * m[c][k];
		}
	}
	for (i = 0; i < 5; ++i) x[i] = m[i][5] / m[i][i];
	return 1;
}

/* the 24 maps that are plain rotations, best and second best. digits: iOS axis i is chip axis 1..3, 4..6 = turned round */
static void best_two(const struct hd2s_hold *h, int n, struct fit *one, struct fit *two)
{
	static const signed char order[6][3] = { { 0, 1, 2 }, { 0, 2, 1 }, { 1, 0, 2 }, { 1, 2, 0 }, { 2, 0, 1 }, { 2, 1, 0 } }, parity[6] = { 1, -1, -1, 1, 1, -1 };
	const double size = 90;
	int p, s, i, k, j;
	one->misfit = two->misfit = 1e9;
	for (p = 0; p < 6; ++p) for (s = 0; s < 8; ++s) {
		int sign[3] = { s & 1 ? -1 : 1, s & 2 ? -1 : 1, s & 4 ? -1 : 1 };
		double m[5][6], x[5], sum = 0;
		struct fit f;
		if (sign[0] * sign[1] * sign[2] * parity[p] < 0) continue;
		memset(m, 0, sizeof m);
		for (i = 0; i < n; ++i) for (int which = 0; which < 2; ++which) {
			double u[3], row[6];
			for (k = 0; k < 3; ++k) u[order[p][k]] = sign[k] * h[i].g[k];
			for (k = 0; k < 3; ++k) row[k] = which ? 2 * h[i].r[k] / size : u[k];
			row[3] = !which; row[4] = which;
			row[5] = which ? dot(h[i].r, h[i].r) / size : dot(h[i].r, u);
			for (k = 0; k < 5; ++k) for (j = 0; j < 6; ++j) m[k][j] += row[k] * row[j];
		}
		if (!solve5(m, x)) continue;
		for (i = 0; i < n; ++i) {
			double u[3], a, b;
			for (k = 0; k < 3; ++k) u[order[p][k]] = sign[k] * h[i].g[k];
			a = dot(x, u) + x[3] - dot(h[i].r, u);
			b = 2 * dot(x, h[i].r) / size + x[4] - dot(h[i].r, h[i].r) / size;
			sum += a * a + b * b;
		}
		f.misfit = sqrt(sum / (2 * n));
		memcpy(f.bias, x, sizeof f.bias);
		f.strength = x[4] * size + dot(x, x);
		f.strength = f.strength > 0 ? sqrt(f.strength) : 0;
		f.map = 0;
		for (k = 0; k < 3; ++k) f.map = f.map * 10 + order[p][k] + (sign[k] > 0 ? 1 : 4);
		if (f.misfit < one->misfit) { *two = *one; *one = f; }
		else if (f.misfit < two->misfit) *two = f;
	}
}

/* smallest eigenvalue of the covariance by its share: 0 = all positions in one plane, 0.33 = even */
static double evenness(const struct hd2s_hold *h, int n)
{
	double mid[3] = { 0, 0, 0 }, c[3][3], least, sum;
	int i, k, j, turn;
	memset(c, 0, sizeof c);
	if (n < 4) return 0;
	for (i = 0; i < n; ++i) for (k = 0; k < 3; ++k) mid[k] += h[i].r[k] / n;
	for (i = 0; i < n; ++i) for (k = 0; k < 3; ++k) for (j = 0; j < 3; ++j) c[k][j] += (h[i].r[k] - mid[k]) * (h[i].r[j] - mid[j]) / (n - 1);
	for (turn = 0; turn < 30; ++turn) {                             /* Jacobi */
		static const signed char pair[3][2] = { { 0, 1 }, { 0, 2 }, { 1, 2 } };
		int a = pair[turn % 3][0], b = pair[turn % 3][1];
		double at, co, si;
		if (c[a][b] == 0) continue;
		at = 0.5 * atan2(2 * c[a][b], c[b][b] - c[a][a]);
		co = cos(at); si = sin(at);
		for (k = 0; k < 3; ++k) { double x = c[k][a], y = c[k][b]; c[k][a] = co * x - si * y; c[k][b] = si * x + co * y; }
		for (k = 0; k < 3; ++k) { double x = c[a][k], y = c[b][k]; c[a][k] = co * x - si * y; c[b][k] = si * x + co * y; }
	}
	least = c[0][0]; sum = c[0][0] + c[1][1] + c[2][2];
	for (k = 1; k < 3; ++k) if (c[k][k] < least) least = c[k][k];
	return least / (sum > 1e-9 ? sum : 1e-9);
}

static int positions(const struct hd2s_hold *h, int n)
{
	int kept[HD2S_HOLDS], count = 0, i, k;
	for (i = 0; i < n; ++i) {
		for (k = 0; k < count; ++k) if (dot(h[i].g, h[kept[k]].g) >= COS_20 && far_(h[i].r, h[kept[k]].r) <= 14) break;
		if (k == count) kept[count++] = i;
	}
	return count;
}

void hd2s_solve(const struct hd2s_hold *hold, int count, struct hd2s_result *out)
{
	struct hd2s_hold h[HD2S_HOLDS];
	struct fit one, two;
	double miss[HD2S_HOLDS], sorted[HD2S_HOLDS], limit;
	int i, k, n = 0, most = 0, best = 0;
	memset(out, 0, sizeof *out);
	if (count > HD2S_HOLDS) count = HD2S_HOLDS;
	for (i = 0; i < count; ++i) {                                   /* the range setting that was used most */
		int same = 0;
		for (k = 0; k < count; ++k) same += !memcmp(hold[i].dac, hold[k].dac, sizeof hold[i].dac);
		if (same > most) { most = same; best = i; }
	}
	for (i = 0; i < count; ++i) if (!memcmp(hold[i].dac, hold[best].dac, sizeof hold[i].dac)) h[n++] = hold[i];
	out->used = n;
	out->positions = positions(h, n);
	out->even = evenness(h, n);
	if (n < HD2S_LEAST || out->positions < HD2S_POSITIONS) return;
	out->enough = 1;
	memcpy(out->dac, hold[best].dac, sizeof out->dac);
	best_two(h, n, &one, &two);
	/* one taken in a jerk or beside iron spoils the fit: without the worst fifth once more */
	for (i = 0; i < n; ++i) {
		double v = fabs(far_(h[i].r, one.bias) - one.strength);
		miss[i] = v;
		for (k = i; k && sorted[k - 1] > v; --k) sorted[k] = sorted[k - 1];
		sorted[k] = v;
	}
	limit = sorted[(int)(n * 0.8)];
	if (limit < 4) limit = 4;
	for (i = k = 0; i < n; ++i) k += miss[i] <= limit;
	if (k >= HD2S_LEAST && k < n) {
		for (i = k = 0; i < n; ++i) if (miss[i] <= limit) h[k++] = h[i];
		n = k;
		best_two(h, n, &one, &two);
	}
	out->used = n;
	out->map = one.map;
	out->misfit = one.misfit;
	out->second = two.misfit;
	out->strength = one.strength;
	out->clear = one.misfit < 6 && two.misfit > 2 * one.misfit && one.strength > 25 && one.strength < 60 && out->even > 0.05;
	for (i = 0; i < 3; ++i) {
		out->bias[i] = (int)floor(one.bias[i] + 0.5);
		if (fabs(one.bias[i]) + one.strength >= 110) out->clear = 0;    /* would leave the chip's range in some positions */
	}
}

int hd2s_new_map(int winner, int in_use)
{
	int opposite = 0, unit;
	for (unit = 100; unit; unit /= 10) { int d = winner / unit % 10; opposite += (d > 3 ? d - 3 : d + 3) * unit; }
	return winner == in_use || opposite == in_use ? 0 : winner;
}
