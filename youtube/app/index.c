/* index.c: see index.h */
#include "index.h"
#include <stdlib.h>
#include <string.h>

enum { WORTH = 200000, SMALL = 4096, LONG = 256 << 10, SEEN = 256, SOON = 12 << 10, HEAD = 128 << 10 };
#define NAME(a, b, c, d) ((uint32_t)(a) << 24 | (b) << 16 | (c) << 8 | (d))

typedef struct { int64_t from; uint32_t v[SEEN]; } window;                    /* a piece of a table that is in hand; from < 0: none */
typedef struct {
	int kind;                                       /* 1 pictures, 2 sound */
	int64_t sizes, places;                          /* where the tables of the sample sizes and of the chunk places begin in the file */
	uint32_t count, chunks;
	int nruns, ntimes, nkeys;
	uint32_t *runs, *times, *keys;                  /* first chunk (from 0), samples in each, first sample | first sample, ticks for each | numbers from 0 */
	int64_t *begins;                                /* time of times[i] */
	window size, place;
	int run;                                        /* where the last one was */
	int64_t chunk, n, at;                           /* sample N, in this chunk, is at AT */
	uint32_t ticks, edit;                           /* in a second; length of the one edit, in the film's ticks */
	int64_t shift, second;                          /* taken off all times; how much later than decoded sample 1 is shown */
	int edits, orders;                              /* there is a list of edits; a table of the order */
	int nal, frame_bits, order_bits;                /* of the H.264 settings: bytes of a length, bits of two numbers; NAL 0 = not usable */
	int64_t before; int before_low, step;           /* order of the last picture that others refer to */
} track;

struct mp4_index {
	index_part part;
	void *ctx[2];
	int64_t end, size;                              /* of the head; of the file */
	track t[2], now;
	uint32_t ticks;
	int tracks, have, bytes;
	uint8_t *head;
};

static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void to_be(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }

static uint8_t *room(mp4_index *x, int n) {
	if (x->bytes + n > HEAD) return NULL;
	x->bytes += n;
	return x->head + x->bytes - n;
}

static uint32_t *numbers(mp4_index *x, int64_t at, uint32_t n) {
	uint8_t *d = n && n <= LONG / 4 ? malloc(n * 4) : NULL;
	if (!d) return NULL;
	if (!x->part(x->ctx[0], at, d, (int)n * 4)) { free(d); return NULL; }
	uint32_t *v = (uint32_t *)(void *)d;
	for (uint32_t i = 0; i < n; i++) v[i] = be(d + 4 * i);
	return v;
}

/* ---- bits of H.264 headers; the 3 after 0 0 is not part of them ---- */
typedef struct { const uint8_t *p, *end; int zeros, left; uint32_t v; } bits;
static int bit(bits *b) {
	if (!b->left) {
		if (b->p < b->end && b->zeros == 2 && *b->p == 3) { b->p++; b->zeros = 0; }
		b->v = b->p < b->end ? *b->p++ : 0;
		b->zeros = b->v ? 0 : b->zeros < 2 ? b->zeros + 1 : 2;
		b->left = 8;
	}
	return b->v >> --b->left & 1;
}
static uint32_t some(bits *b, int n) { uint32_t v = 0; while (n--) v = v << 1 | bit(b); return v; }
static uint32_t code(bits *b) {
	int n = 0;
	while (!bit(b)) if (++n > 31) return UINT32_MAX;
	return (1u << n) - 1 + some(b, n);
}

/* From the settings box: how the number for the order is written. */
static void settings(track *t, const uint8_t *d, int n) {
	int i = 0;
	while (i + 24 < n && memcmp(d + i, "avcC", 4)) i++;
	if (i + 24 >= n || (d[i + 9] & 31) != 1) return;                          /* one SPS */
	const int size = d[i + 10] << 8 | d[i + 11];
	if (i + 12 + size > n || size < 5) return;
	bits b = { d + i + 13, d + i + 12 + size, 0, 0, 0 };
	const uint32_t profile = some(&b, 8);
	some(&b, 16);
	code(&b);
	if (profile >= 100) {
		if (code(&b) != 1) return;                  /* 4:2:0 */
		code(&b); code(&b);
		if (some(&b, 2)) return;                    /* no lossless, no own matrices */
	} else if (profile != 66 && profile != 77 && profile != 88) return;
	const uint32_t frame = code(&b) + 4, kind = code(&b), order = code(&b) + 4;
	code(&b); some(&b, 1); code(&b); code(&b);
	if (kind || frame > 16 || order > 16 || !bit(&b)) return;                  /* whole pictures only */
	t->frame_bits = (int)frame; t->order_bits = (int)order;
	t->nal = (d[i + 8] & 3) + 1;
}

/* The boxes from A to B. Copies them into the small head; the long tables with their first entries only. 0: unusual. */
static int walk(mp4_index *x, int64_t a, int64_t b, uint32_t in) {
	track *t = &x->now;
	for (int many = 0; a < b; many++) {
		uint8_t h[20], *to;
		if (many > 20 || a + 8 > b || !x->part(x->ctx[0], a, h, a + 20 <= b ? 20 : 8)) return 0;
		const int64_t n = be(h), at = a;
		const uint32_t name = be(h + 4), k = be(h + 12);
		if (n < 8 || a + n > b) return 0;
		a += n;
		switch (name) {
		case NAME('u','d','t','a'):
			if (in != NAME('m','o','o','v')) return 0;
			continue;
		case NAME('e','d','t','s'):                 /* one edit that begins with the first picture; not in the small head */
			if (n != 36 || t->edits++ || !(to = room(x, 36)) || !x->part(x->ctx[0], at, to, 36)) return 0;
			x->bytes -= 36;
			if (be(to + 12) != NAME('e','l','s','t') || be(to + 8) != 28 || be(to + 16) || be(to + 20) != 1 || be(to + 32) != 65536) return 0;
			t->edit = be(to + 24); t->shift = be(to + 28);
			continue;
		case NAME('c','t','t','s'):
			if (t->orders++ || n < 32 || !(to = room(x, 32)) || !x->part(x->ctx[0], at, to, 32)) return 0;
			x->bytes -= 32;
			t->second = be(to + (be(to + 16) > 1 ? 20 : 28));
			if (be(to + 8) || n != 16 + 8 * (int64_t)k || be(to + 20) != t->shift) return 0;
			continue;
		case NAME('t','r','a','k'): case NAME('m','d','i','a'): case NAME('m','i','n','f'): case NAME('s','t','b','l'): {
			const int begin = x->bytes;
			if (name == NAME('t','r','a','k')) { if (x->tracks++ == 2) return 0; memset(t, 0, sizeof *t); x->have = 0; }
			if (!(to = room(x, 8))) return 0;
			memcpy(to, h, 8);
			if (name == NAME('t','r','a','k') && a + 8 < b) x->part(x->ctx[0], a, NULL, 8);        /* the next track meanwhile */
			if (!walk(x, at + 8, a, name)) return 0;
			to_be(x->head + begin, x->bytes - begin);
			if (name == NAME('t','r','a','k')) {
				if (!t->kind || x->have != (t->kind == 1 ? 31 : 15) || x->t[t->kind - 1].kind) return 0;
				x->t[t->kind - 1] = *t;
				memset(t, 0, sizeof *t);
			}
			continue; }
		case NAME('s','t','t','s'):
			if (x->have & 1 || n > SMALL || n != 16 + 8 * (int64_t)k || !k || !(t->times = numbers(x, at + 16, 2 * k))) return 0;
			t->ntimes = (int)k; x->have |= 1;
			break;                                  /* as it is */
		case NAME('s','t','s','c'):
			if (t->edits && !t->nal) return 0;      /* the 3gp films (H.263): refused in the end, so say it at once, before this long table is loaded */
			if (x->have & 2 || n < 28 || n != 16 + 12 * (int64_t)k || !(t->runs = numbers(x, at + 16, 3 * k))) return 0;
			t->nruns = (int)k; x->have |= 2;
			if (!(to = room(x, 28)) || !x->part(x->ctx[0], at, to, 28)) return 0;
			to_be(to, 28); to_be(to + 12, 1);
			continue;
		case NAME('s','t','c','o'):
			if (x->have & 4 || n < 20 || n != 16 + 4 * (int64_t)k || !(to = room(x, 20)) || !x->part(x->ctx[0], at, to, 20)) return 0;
			t->places = at + 16; t->chunks = k; x->have |= 4;
			to_be(to, 20); to_be(to + 12, 1);
			continue;
		case NAME('s','t','s','z'):                 /* K: one size for all, 0 = a table */
			if (x->have & 8 || n < 24 || k || n != 20 + 4 * (int64_t)be(h + 16) || !(to = room(x, 24)) || !x->part(x->ctx[0], at, to, 24)) return 0;
			if (x->tracks == 1) x->part(x->ctx[0], x->end, NULL, 0);
			t->sizes = at + 20; t->count = be(h + 16); x->have |= 8;
			to_be(to, 24); to_be(to + 16, 1);
			continue;
		case NAME('s','t','s','s'):
			if (x->have & 16 || n < 20 || n != 16 + 4 * (int64_t)k || !(t->keys = numbers(x, at + 16, k))) return 0;
			t->nkeys = (int)k; x->have |= 16;
			if (!(to = room(x, 20)) || !x->part(x->ctx[0], at, to, 20)) return 0;
			to_be(to, 20); to_be(to + 12, 1);
			continue;
		case NAME('m','v','h','d'): case NAME('t','k','h','d'): case NAME('m','d','h','d'): case NAME('h','d','l','r'):
		case NAME('v','m','h','d'): case NAME('s','m','h','d'): case NAME('d','i','n','f'): case NAME('s','t','s','d'):
			break;
		default: return 0;                          /* co64, mvex, ... */
		}
		if (n > SMALL || !(to = room(x, (int)n)) || !x->part(x->ctx[0], at, to, (int)n)) return 0;
		if (name == NAME('m','v','h','d') && n >= 24) x->ticks = to[8] ? 0 : be(to + 20);
		if (name == NAME('m','d','h','d') && n >= 24) t->ticks = to[8] ? 0 : be(to + 20);
		if (name == NAME('s','t','s','d')) settings(t, to, (int)n);
		if (name == NAME('h','d','l','r') && n >= 20) t->kind = !memcmp(to + 16, "vide", 4) ? 1 : !memcmp(to + 16, "soun", 4) ? 2 : 0;
	}
	return 1;
}

/* Do the short tables say the same as the long ones are long? */
static int in_order(mp4_index *x, track *t) {
	uint64_t n = 0;
	for (int i = 0; i < t->nruns; i++) {            /* first chunk, samples in each, kind of sample */
		uint32_t *r = t->runs + 3 * i, first = r[0] - 1, next = i + 1 < t->nruns ? r[3] - 1 : t->chunks;
		if (r[2] != 1 || !r[1] || r[1] > 4096 || (!i && first) || next <= first || next > t->chunks) return 0;
		r[0] = first; r[2] = (uint32_t)n;
		n += (uint64_t)(next - first) * r[1];
		if (n > t->count) return 0;
	}
	if (n != t->count || !(t->begins = malloc(t->ntimes * sizeof *t->begins))) return 0;
	int64_t time = 0;
	n = 0;
	for (int i = 0; i < t->ntimes; i++) {
		uint32_t *r = t->times + 2 * i, many = r[0];
		if (!many || !r[1] || r[1] > 1 << 24) return 0;
		r[0] = (uint32_t)n; t->begins[i] = time;
		n += many; time += (int64_t)many * r[1];
		if (n > t->count) return 0;
	}
	if (n != t->count) return 0;
	if (t->edits != t->orders || (t->edits && (t->kind != 1 || t->ntimes != 1 || !t->nal || !x->ticks || (uint64_t)t->edit * t->ticks != (uint64_t)time * x->ticks))) return 0;
	for (int i = 0; i < t->nkeys; i++) {
		if (!t->keys[i] || t->keys[i] > t->count || (i ? t->keys[i] - 1 <= t->keys[i - 1] : t->keys[i] != 1)) return 0;
		t->keys[i]--;
	}
	t->size.from = t->place.from = t->chunk = -1;
	return 1;
}

mp4_index *index_open(index_part part, void *pictures, void *sound, int64_t size) {
	mp4_index *x = calloc(1, sizeof *x);
	if (!x) return NULL;
	x->part = part;
	x->ctx[0] = pictures; x->ctx[1] = sound;
	x->size = size;
	x->head = malloc(HEAD);
	uint8_t h[8], *to;
	int64_t at = 0;
	int good = x->head != NULL;
	for (int i = 0; good; i++) {
		good = i < 4 && at + 8 <= size && part(pictures, at, h, 8);
		const int64_t n = be(h);
		if (!good || be(h + 4) == NAME('m','o','o','v')) {
			good = good && n >= WORTH && at + n < size && (to = room(x, 8)) != NULL;
			if (!good) break;
			memcpy(to, h, 8);
			const int begin = x->bytes - 8;
			x->end = at + n;
			good = walk(x, at + 8, at + n, be(h + 4)) && x->tracks == 2 && in_order(x, &x->t[0]) && in_order(x, &x->t[1]);
			to_be(x->head + begin, x->bytes - begin);
			break;
		}
		good = n >= 8 && n <= SMALL && be(h + 4) != NAME('m','d','a','t') && (to = room(x, (int)n)) != NULL && part(pictures, at, to, (int)n);
		at += n;
	}
	if (good) return x;
	index_close(x);
	return NULL;
}

void index_close(mp4_index *x) {
	if (!x) return;
	track *all[3] = { &x->t[0], &x->t[1], &x->now };
	for (int i = 0; i < 3; i++) { free(all[i]->runs); free(all[i]->times); free(all[i]->keys); free(all[i]->begins); }
	free(x->head);
	free(x);
}

const uint8_t *index_head(mp4_index *x, int *bytes) { *bytes = x->bytes; return x->head; }

/* entry N of the table at TABLE with COUNT entries; asks for what comes after it in good time */
static int entry(mp4_index *x, int which, window *w, int64_t table, uint32_t count, int64_t n, uint32_t *v) {
	if (w->from < 0 || n < w->from || n >= w->from + SEEN) {
		const int64_t from = n & ~(int64_t)(SEEN - 1), end = table + 4 * (int64_t)count;
		const int many = count - from < SEEN ? (int)(count - from) : SEEN;
		w->from = -1;
		if (!x->part(x->ctx[which], table + 4 * from, (uint8_t *)w->v, 4 * many)) return 0;
		w->from = from;
		if (table + 4 * from + SOON < end) x->part(x->ctx[which], table + 4 * from + SOON, NULL, 4);
	}
	*v = be((const uint8_t *)&w->v[n - w->from]);
	return 1;
}

int index_sample(mp4_index *x, int which, int64_t n, mp4_sample *s) {
	track *t = &x->t[which];
	uint32_t v;
	if (n < 0 || n >= t->count) return 0;
	while (n < t->runs[3 * t->run + 2]) t->run--;
	while (t->run + 1 < t->nruns && n >= t->runs[3 * t->run + 5]) t->run++;
	const uint32_t *r = t->runs + 3 * t->run;
	const int64_t k = (n - r[2]) / r[1], chunk = r[0] + k;
	if (chunk != t->chunk || n < t->n) {
		t->chunk = -1;
		if (!entry(x, which, &t->place, t->places, t->chunks, chunk, &v)) return -1;
		if (v < x->end) return -2;
		t->chunk = chunk; t->at = v; t->n = r[2] + k * r[1];
	}
	for (;;) {
		if (!entry(x, which, &t->size, t->sizes, t->count, t->n, &v)) return -1;
		if (!v || v > 4 << 20 || t->at + v > x->size) return -2;
		if (t->n == n) break;
		t->at += v; t->n++;
	}
	s->at = t->at;
	s->bytes = (int)v;
	int a = 0, b = t->ntimes;
	while (b - a > 1) { int m = (a + b) / 2; if (t->times[2 * m] <= n) a = m; else b = m; }
	s->time = t->begins[a] + (n - t->times[2 * a]) * t->times[2 * a + 1] - t->shift;
	s->key = 1;
	if (t->nkeys) {
		a = 0; b = t->nkeys;
		while (b - a > 1) { int m = (a + b) / 2; if (t->keys[m] <= n) a = m; else b = m; }
		s->key = t->keys[a] == n;
	}
	return 1;
}

int index_reorders(mp4_index *x) { return x->t[0].orders; }

/* Number of the order in the picture D; *REFERS: others may refer to it. -1: none found. The first bytes are enough. */
static int number(track *t, const uint8_t *d, int bytes, int *kind, int *refers) {
	for (int at = 0; at + t->nal + 6 < bytes;) {
		uint32_t size = 0;
		for (int i = 0; i < t->nal; i++) size = size << 8 | d[at++];
		if (!size) return -1;
		*kind = d[at] & 31; *refers = d[at] & 0x60;
		if (*kind != 1 && *kind != 5) { if (size > (uint32_t)(bytes - at)) return -1; at += (int)size; continue; }
		bits b = { d + at + 1, size < (uint32_t)(bytes - at) ? d + at + size : d + bytes, 0, 0, 0 };
		code(&b); code(&b); code(&b);
		some(&b, t->frame_bits);
		if (*kind == 5) code(&b);
		return (int)some(&b, t->order_bits);
	}
	return -1;
}

/* Most count by 2 from picture to picture, some by 1. Sample 1 tells it: where it belongs is at the beginning of the table. */
static int find_step(mp4_index *x) {
	track *t = &x->t[0];
	uint8_t d[512];
	int kind, refers;
	mp4_sample s;
	const int64_t later = t->second - t->shift, place = 1 + later / (int64_t)t->times[1];
	if (t->count < 2 || (t->nkeys > 1 && t->keys[1] == 1) || later % (int64_t)t->times[1] || place < 1 || index_sample(x, 0, 1, &s) != 1) return 0;
	const int many = s.bytes < (int)sizeof d ? s.bytes : (int)sizeof d;
	if (!x->part(x->ctx[0], s.at, d, many)) return 0;
	const int low = number(t, d, many, &kind, &refers);
	if (kind != 1 || (low != place && low != 2 * place)) return 0;
	return t->step = (int)(low / place);
}

int index_order(mp4_index *x, const uint8_t *d, int bytes, int64_t n, int64_t *shown) {
	track *t = &x->t[0];
	int kind = 0, refers = 0;
	const int low = number(t, d, bytes, &kind, &refers), all = 1 << t->order_bits;
	if (low < 0 || (!t->step && !find_step(x))) return 0;
	if (kind == 5) { t->before = 0; t->before_low = 0; }
	int64_t high = t->before;
	if (kind != 5) {
		if (low < t->before_low && t->before_low - low >= all / 2) high += all;
		else if (low > t->before_low && low - t->before_low > all / 2) high -= all;
	}
	if (refers) { t->before = high; t->before_low = low; }
	int a = 0, z = t->nkeys;
	while (z - a > 1) { int m = (a + z) / 2; if (t->keys[m] <= n) a = m; else z = m; }
	const int64_t order = high + low, place = t->keys[a] + order / t->step;
	if ((kind == 5) != (t->keys[a] == n) || (kind == 5 && order) || order < 0 || order % t->step || place >= (a + 1 < t->nkeys ? t->keys[a + 1] : t->count)) return 0;
	*shown = place * t->times[1];
	return 1;
}

int64_t index_find(mp4_index *x, int which, int64_t time) {
	track *t = &x->t[which];
	int a = 0, b = t->ntimes;
	if (time < 0) time = 0;
	while (b - a > 1) { int m = (a + b) / 2; if (t->begins[m] <= time) a = m; else b = m; }
	int64_t n = t->times[2 * a] + (time - t->begins[a]) / t->times[2 * a + 1];
	if (n >= t->count) n = t->count - 1;
	if (!t->nkeys) return n;
	a = 0; b = t->nkeys;
	while (b - a > 1) { int m = (a + b) / 2; if (t->keys[m] <= n) a = m; else b = m; }
	return t->keys[a];
}
