/* hd2vdec.c: see hd2vdec.h. Own code. */
#include "hd2vdec.h"
#include "hd2vdec_abi.h"
#include "leo_sps.h"
#include <stdlib.h>
#include <string.h>

enum { TIMES = 64, STUCK_MS = 2500, BEFORE_ZERO = 10000 };

struct hd2vdec {
	const hd2vdec_way *way;
	void *c;
	uint8_t head[HD2VDEC_HEAD];
	int head_bytes, len_bytes;                      /* len_bytes 0 = start codes in the file */
	leo_sps film;
	uint8_t *in;
	const uint8_t *out;
	int slots, slot_bytes, pictures, picture_bytes;
	int error, away, quiet;                         /* away: inputs at the DSP; quiet: ms without a sign although it has some */
	int64_t at[TIMES];                              /* the exact times; the DSP carries milliseconds */
	uint64_t ms[TIMES];
	int n, since, ending;                           /* since: data given since the last jump */
};

#ifdef __APPLE__
#include <dlfcn.h>
#include <mach/mach.h>
#define IOKIT "/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit"
/* looked up at run time: the program starts without IOKit as before */
typedef struct {
	kern_return_t (*call)(mach_port_t, uint32_t, const uint64_t *, uint32_t, const void *, size_t, uint64_t *, uint32_t *, void *, size_t *);
	kern_return_t (*close)(mach_port_t);
	mach_port_t port;
} kernel_way;
static void *kernel_open(void) {
	void *l = dlopen(IOKIT, RTLD_LAZY);
	if (!l) return NULL;
	void *(*match)(const char *) = (void *(*)(const char *))dlsym(l, "IOServiceMatching");
	mach_port_t (*find)(mach_port_t, void *) = (mach_port_t (*)(mach_port_t, void *))dlsym(l, "IOServiceGetMatchingService");
	kern_return_t (*open)(mach_port_t, mach_port_t, uint32_t, mach_port_t *) = (kern_return_t (*)(mach_port_t, mach_port_t, uint32_t, mach_port_t *))dlsym(l, "IOServiceOpen");
	kern_return_t (*drop)(mach_port_t) = (kern_return_t (*)(mach_port_t))dlsym(l, "IOObjectRelease");
	kernel_way *k = calloc(1, sizeof *k);
	if (!k) return NULL;
	k->call = (kern_return_t (*)(mach_port_t, uint32_t, const uint64_t *, uint32_t, const void *, size_t, uint64_t *, uint32_t *, void *, size_t *))dlsym(l, "IOConnectCallMethod");
	k->close = (kern_return_t (*)(mach_port_t))dlsym(l, "IOServiceClose");
	void *m = match && find && open && drop && k->call && k->close ? match(HD2VDEC_SERVICE) : NULL;
	mach_port_t s = m ? find(0, m) : 0;             /* takes over the dictionary */
	if (s) {
		if (open(s, mach_task_self(), 0, &k->port)) k->port = 0;
		drop(s);
	}
	if (!k->port) { free(k); return NULL; }
	return k;
}
static int kernel_call(void *c, int what, const uint64_t *in, int nin, const void *head, int bytes, uint64_t *out, int nout) {
	kernel_way *k = c;
	uint32_t n = (uint32_t)nout;
	return k->call(k->port, (uint32_t)what, in, (uint32_t)nin, head, (size_t)bytes, out, &n, NULL, NULL) || n < (uint32_t)nout;
}
static void kernel_close(void *c) {
	kernel_way *k = c;
	k->close(k->port);
	free(k);
}
int hd2vdec_there(void) {
	static int known;                               /* 1 no, 2 yes; it does not change until the next start */
	if (!known) {
		void *l = dlopen(IOKIT, RTLD_LAZY);
		void *(*match)(const char *) = l ? (void *(*)(const char *))dlsym(l, "IOServiceMatching") : NULL;
		mach_port_t (*find)(mach_port_t, void *) = l ? (mach_port_t (*)(mach_port_t, void *))dlsym(l, "IOServiceGetMatchingService") : NULL;
		known = match && find && find(0, match(HD2VDEC_SERVICE)) ? 2 : 1;
	}
	return known == 2;
}
static const hd2vdec_way kernel = { kernel_open, kernel_call, kernel_close };
const hd2vdec_way *hd2vdec_the_way = &kernel;
#else
const hd2vdec_way *hd2vdec_the_way;
int hd2vdec_there(void) { return hd2vdec_the_way != NULL; }
#endif

static int ask(hd2vdec *d, int what, const uint64_t *in, int nin, uint64_t *out, int nout) {
	if (d->way->call(d->c, what, in, nin, NULL, 0, out, nout)) return d->error = HD2VDEC_BAD_CALL;
	int r = (int)(int64_t)out[0];
	return r;
}

/* ---- the headers: avcC -> start codes ---- */
static int add(hd2vdec *d, const uint8_t *p, int n) {
	if (n < 2 || d->head_bytes + n + 4 > HD2VDEC_HEAD) return 0;
	memcpy(d->head + d->head_bytes, "\0\0\0\1", 4);
	memcpy(d->head + d->head_bytes + 4, p, (size_t)n);
	d->head_bytes += n + 4;
	return 1;
}
static int headers(hd2vdec *d, const uint8_t *e, int n) {
	if (!e || n < 8) return 0;
	if (e[0] != 1) {                                /* start codes already */
		const uint8_t *s, *p;
		int a = (int)leo_nal_find(e, (uint32_t)n, 7, &s), b = (int)leo_nal_find(e, (uint32_t)n, 8, &p);
		return a && b && add(d, s, a) && add(d, p, b);
	}
	d->len_bytes = (e[4] & 3) + 1;
	int at = 5;
	for (int kind = 0; kind < 2; kind++) {
		if (at >= n) return 0;
		int count = kind ? e[at] : e[at] & 31;
		at++;
		if (!count) return 0;
		while (count--) {
			if (at + 2 > n) return 0;
			int k = e[at] << 8 | e[at + 1];
			at += 2;
			if (k > n - at || !add(d, e + at, k)) return 0;
			at += k;
		}
	}
	return 1;
}

hd2vdec *hd2vdec_open(const uint8_t *extra, int bytes, int *why) {
	int none, r = 0;
	if (!why) why = &none;
	*why = HD2_NO;
	hd2vdec *d = hd2vdec_the_way ? calloc(1, sizeof *d) : NULL;
	if (!d) return NULL;
	const uint8_t *sps;
	uint32_t n;
	uint64_t o[11] = { 0 };
	d->way = hd2vdec_the_way;
	if (!headers(d, extra, bytes) || !(n = leo_nal_find(d->head, (uint32_t)d->head_bytes, 7, &sps)) || !leo_sps_read(sps, n, &d->film)) { free(d); return NULL; }
	d->c = d->way->open();
	if (!d->c) { free(d); return NULL; }            /* no leo_vdec=1, or another program has it */
	if (d->way->call(d->c, HD2VDEC_OPEN, NULL, 0, d->head, d->head_bytes, o, 11) || (r = (int)(int64_t)o[0]) != 0 || o[10] != HD2VDEC_INTERFACE ||
	    o[7] != d->film.width || o[8] != d->film.height || o[6] < o[7] * o[8] * 3 / 2) {
		if (r == HD2VDEC_NOT_READY) *why = HD2_LATER;
		hd2vdec_close(d);
		return NULL;
	}
	d->in = (uint8_t *)(uintptr_t)o[1]; d->slots = (int)o[2]; d->slot_bytes = (int)o[3];
	d->out = (const uint8_t *)(uintptr_t)o[4]; d->pictures = (int)o[5]; d->picture_bytes = (int)o[6];
	*why = 0;
	return d;
}

void hd2vdec_close(hd2vdec *d) {
	if (!d) return;
	if (d->c) d->way->close(d->c);
	free(d);
}
int hd2vdec_error(hd2vdec *d) { return d->error; }

/* lengths -> start codes; the bytes needed, -1 = damaged or too much */
static int convert(const hd2vdec *d, uint8_t *to, int room, const uint8_t *p, int n) {
	int at = 0, w = 0;
	if (!d->len_bytes) { if (n > room) return -1; memcpy(to, p, (size_t)n); return n; }
	while (at < n) {
		uint32_t k = 0;
		if (at + d->len_bytes > n) return -1;
		for (int i = 0; i < d->len_bytes; i++) k = k << 8 | p[at++];
		if (k > (uint32_t)(n - at) || w + 4 + (int64_t)k > room) return -1;
		if (!k) continue;
		memcpy(to + w, "\0\0\0\1", 4);
		memcpy(to + w + 4, p + at, k);
		w += 4 + (int)k;
		at += (int)k;
	}
	return w;
}

int hd2vdec_send(hd2vdec *d, const uint8_t *data, int bytes, int key, int64_t at) {
	uint64_t out[1], in[3];
	if (d->error) return -1;
	int slot = ask(d, HD2VDEC_SLOT, NULL, 0, out, 1), n = 0;
	if (slot == HD2VDEC_BUSY) return 0;
	if (slot < 0 || slot >= d->slots) { d->error = slot < 0 ? slot : HD2VDEC_DAMAGED; return -1; }
	uint8_t *to = d->in + (size_t)slot * (size_t)d->slot_bytes;
	if (key) { memcpy(to, d->head, (size_t)d->head_bytes); n = d->head_bytes; }
	int k = convert(d, to + n, d->slot_bytes - n, data, bytes);
	if (k <= 0) { d->error = HD2VDEC_BAD_FILM; return -1; }
	int64_t ms = at / 1000 + BEFORE_ZERO;           /* the first pictures may lie a little before 0 */
	if (ms < 0) ms = 0;
	d->at[d->n % TIMES] = at;
	d->ms[d->n % TIMES] = (uint64_t)ms;
	d->n++;
	in[0] = (uint64_t)slot; in[1] = (uint64_t)(n + k); in[2] = (uint64_t)ms;
	int r = ask(d, HD2VDEC_SEND, in, 3, out, 1);
	if (r) { d->error = r; return -1; }
	d->away++;
	d->since++;
	return 1;
}

int hd2vdec_next(hd2vdec *d, int ms, hd2vdec_picture *p) {
	uint64_t in[1] = { (uint64_t)(ms < 0 ? 0 : ms) }, o[5] = { 0 };
	if (d->error) return HD2_FAILED;
	int before = d->away, kind = ask(d, HD2VDEC_NEXT, in, 1, o, 5);
	if (d->error) return HD2_FAILED;
	d->away = (int)o[4];
	if (kind == HD2VDEC_FAILED) { d->error = HD2VDEC_SILENT; return HD2_FAILED; }
	if (kind != HD2VDEC_NONE || d->away < before || (!d->away && !d->ending)) d->quiet = 0;
	else d->quiet += ms;
	if (kind == HD2VDEC_ENDED) return HD2_END;
	if (kind != HD2VDEC_FRAME) {
		if (d->quiet >= STUCK_MS) { d->error = HD2VDEC_SILENT; return HD2_FAILED; }
		return HD2_NOTHING;
	}
	if (o[1] >= (uint64_t)d->pictures) { d->error = HD2VDEC_DAMAGED; return HD2_FAILED; }
	p->index = (int)o[1];
	p->damaged = (int)o[3];
	p->row = (int)d->film.width;
	p->width = (int)d->film.shown_w;
	p->height = (int)d->film.shown_h;
	p->matrix = (int)d->film.matrix;
	const uint8_t *y = d->out + (size_t)p->index * (size_t)d->picture_bytes;
	p->y = y + d->film.top * d->film.width + d->film.left;
	p->vu = y + d->film.width * d->film.height + d->film.top / 2 * d->film.width + (d->film.left & ~1u);
	p->at = ((int64_t)o[2] - BEFORE_ZERO) * 1000;
	for (int i = d->n > TIMES ? d->n - TIMES : 0; i < d->n; i++) if (d->ms[i % TIMES] == o[2]) p->at = d->at[i % TIMES];
	return HD2_PICTURE;
}

void hd2vdec_give(hd2vdec *d, int index) {
	uint64_t in[1] = { (uint64_t)index }, out[1];
	if (d->error) return;
	int r = ask(d, HD2VDEC_GIVE, in, 1, out, 1);
	if (r) d->error = r;
}
int hd2vdec_finish(hd2vdec *d) {
	uint64_t out[1];
	d->ending = 1;
	if (!d->error) { int r = ask(d, HD2VDEC_FINISH, NULL, 0, out, 1); if (r) d->error = r; }
	return d->error;
}
int hd2vdec_flush(hd2vdec *d) {
	uint64_t out[1];
	if (!d->since && !d->ending) return d->error;   /* nothing inside: the DSP is not asked to empty an empty decoder */
	if (!d->error) { int r = ask(d, HD2VDEC_FLUSH, NULL, 0, out, 1); if (r) d->error = r; }
	d->away = d->quiet = d->since = d->ending = 0;
	return d->error;
}
