/* The kernel's driver (kernel/IOS6LeoGLDriver.cpp) as the one who draws. iOS only. */
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
#include "hgl.h"
#include "../kernel/hd2gl_driver.h"

typedef uint32_t port;
static port connection;
static int (*call)(port, uint32_t, const uint64_t *, uint32_t, const void *, size_t, uint64_t *, uint32_t *, void *, size_t *);

static int gpu_submit(const void *list, uint32_t bytes, struct hgl_image *const *images)
{
	static unsigned told;
	uint64_t out[2] = { 0, 0 };
	uint32_t n = 2;
	uint64_t since = hgl_now();
	int r = call(connection, HD2GL_CALL_DRAW, 0, 0, list, bytes, out, &n, 0, 0);
	hgl_cost_time(HGL_T_KERNEL, since);
	(void) images;
	if (!r && !out[0]) return 0;
	if (told++ < 20) hgl_log("gpu: list not drawn, error %#x reason %u at %u", r, (unsigned) out[0], (unsigned) out[1]);
	if (r || out[0] == HD2GL_NO_GPU || !HD2GL_NOTHING_DRAWN(out[0])) return -1;
	return HGL_NOT_THIS_ONE;
}

void hgl_gpu_report(unsigned kind, unsigned a, unsigned b)
{
	uint64_t in[3] = { kind, a, b };
	if (connection) call(connection, HD2GL_CALL_REPORT, in, 3, 0, 0, 0, 0, 0, 0);
}

int hgl_gpu_log(const char *text, unsigned bytes)
{
	return connection ? call(connection, HD2GL_CALL_LOG, 0, 0, text, bytes, 0, 0, 0, 0) : -1;
}

/* Where a picture lies: in a buffer of the kernel, or (no buffer to be had) in ordinary memory. Lists with one of the second kind are drawn by the CPU,
   so those get a buffer as soon as there is one (gpu_settle). The kernel gives at most HD2GL_MAX_BUFFERS, and refuses when the phone has little memory left.
   Buffers that nobody needs any more wait in kept[] for the next picture with as many pages: making one costs two maps in the kernel. Lists are finished
   when submit returns, so nothing is drawn from a buffer that lies there */
#define KEPT 48u
#define KEPT_BYTES (1024u * 1024u)
#define NO_BUFFER 0x80000000u           /* in an id: the kernel never gives such a number */
#define AGAIN 1000000u                  /* us without asking after a refusal: each one may wait in the kernel */
static struct { uint32_t id, bytes; uint8_t *base; unsigned since; } kept[KEPT];
static uint32_t kept_bytes, kept_now;
static struct hgl_image *live[HD2GL_MAX_BUFFERS];
static unsigned used[HD2GL_MAX_BUFFERS], round_now = 1;         /* number of the last list that needed it */
static uint32_t have, have_bytes;       /* buffers of the kernel we hold, kept[] included */
static uint64_t not_before;
static struct { unsigned no_memory, full, moved_in, moved_out; } moves;       /* no_memory: the kernel said no; full: its number or its 24 MB were used up */
static void tell_moves(unsigned n)
{
	if (n & (n - 1)) return;        /* the 2^n-th */
	hgl_log("gpu: buffers %u, %u KiB; no memory %u times, all in use %u times; pictures moved in later %u, moved out %u", (unsigned) have, (unsigned) (have_bytes >> 10),
	        moves.no_memory, moves.full, moves.moved_in, moves.moved_out);
}
static uint32_t pages(uint32_t bytes) { return (bytes + 4095u) & ~4095u; }

static void to_kernel(uint32_t id, uint32_t bytes)
{
	uint64_t in = id;
	call(connection, HD2GL_CALL_FREE, &in, 1, 0, 0, 0, 0, 0, 0);
	have--; have_bytes -= bytes;
}
static int drop_oldest(void)
{
	unsigned k, old = KEPT;
	for (k = 0; k < KEPT; k++) if (kept[k].id && (old == KEPT || kept_now - kept[k].since > kept_now - kept[old].since)) old = k;
	if (old == KEPT) return 0;
	to_kernel(kept[old].id, kept[old].bytes);
	kept_bytes -= kept[old].bytes;
	kept[old].id = 0;
	return 1;
}
static void plain_release(struct hgl_image *i) { free(i->base); free(i); }
static void gpu_release(struct hgl_image *i)
{
	uint32_t bytes = pages(i->bytes);
	unsigned k;
	live[(uintptr_t) i->owner] = 0;
	if (bytes > KEPT_BYTES) to_kernel(i->id, bytes);
	else {
		while (kept_bytes + bytes > KEPT_BYTES) drop_oldest();
		for (;;) {
			for (k = 0; k < KEPT && kept[k].id; k++) ;
			if (k < KEPT) break;
			drop_oldest();
		}
		kept[k].id = i->id; kept[k].bytes = bytes; kept[k].base = i->base; kept[k].since = ++kept_now;
		kept_bytes += bytes;
	}
	free(i);
}
/* The picture that no list needed for the longest time goes to ordinary memory */
static int move_out(void)
{
	static uint32_t number;
	struct hgl_image *i;
	uint8_t *base;
	unsigned k, old = HD2GL_MAX_BUFFERS;
	for (k = 0; k < HD2GL_MAX_BUFFERS; k++)
		if (live[k] && used[k] != round_now && (old == HD2GL_MAX_BUFFERS || round_now - used[k] > round_now - used[old])) old = k;
	if (old == HD2GL_MAX_BUFFERS) return 0;
	i = live[old];
	if (!(base = (uint8_t *) malloc(i->bytes))) return 0;
	memcpy(base, i->base, i->bytes);
	to_kernel(i->id, pages(i->bytes));
	live[old] = 0;
	i->base = base; i->owner = 0; i->release = plain_release;
	i->id = NO_BUFFER | 0x40000000u | (++number & 0x3fffffffu);      /* other numbers than those of gpu_image */
	moves.moved_out++;
	return 1;
}
/* A buffer for a picture that lies in ordinary memory now; what is in it is copied. 0 = there is none */
static int move_in(struct hgl_image *i)
{
	uint32_t bytes = pages(i->bytes), id = 0, n;
	uint8_t *base = 0;
	unsigned k, slot;
	for (k = 0; k < KEPT; k++) if (kept[k].id && kept[k].bytes == bytes) break;
	if (k < KEPT) {
		id = kept[k].id; base = kept[k].base;
		kept_bytes -= bytes;
		kept[k].id = 0;
	} else {
		if (bytes > HD2GL_MAX_BUFFER_BYTES || (not_before && hgl_now() < not_before)) return 0;
		while (have >= HD2GL_MAX_BUFFERS || have_bytes + bytes > HD2GL_MAX_BUFFER_BYTES) if (!drop_oldest()) {
			tell_moves(++moves.full);
			if (!move_out()) return 0;
		}
		for (;;) {
			uint64_t in = i->bytes, out[2] = { 0, 0 };
			n = 2;
			if (!call(connection, HD2GL_CALL_NEW, &in, 1, 0, 0, out, &n, 0, 0) && out[0] && out[1]) { id = (uint32_t) out[0]; base = (uint8_t *) (uintptr_t) out[1]; break; }
			tell_moves(++moves.no_memory);
			for (k = 0; drop_oldest(); ) k = 1;
			if (!k) { not_before = hgl_now() + AGAIN; return 0; }           /* nothing left to give back */
		}
		not_before = 0;
		have++; have_bytes += bytes;
	}
	for (slot = 0; slot < HD2GL_MAX_BUFFERS && live[slot]; slot++) ;
	if (slot == HD2GL_MAX_BUFFERS) { to_kernel(id, bytes); return 0; }             /* cannot be: have counts them */
	memcpy(base, i->base, i->bytes);
	free(i->base);
	i->base = base; i->id = id; i->owner = (void *) (uintptr_t) slot; i->release = gpu_release;
	live[slot] = i; used[slot] = round_now;
	return 1;
}

static struct hgl_image *gpu_image(uint32_t format, uint32_t w, uint32_t h)
{
	struct hgl_image *i = hgl_soft_image(format, w, h);
	if (!i) return 0;
	i->id |= NO_BUFFER;
	(void) move_in(i);
	return i;
}

/* before a list is put together: its pictures stay where they are, and those without a buffer get one if possible */
static void gpu_settle(struct hgl_image *const *images, unsigned n)
{
	unsigned k;
	if (!++round_now) round_now = 1;
	for (k = 0; k < n; k++) if (images[k]->release == gpu_release) used[(uintptr_t) images[k]->owner] = round_now;
	for (k = 0; k < n; k++) if (images[k]->kind == HD2GL_BUFFER && images[k]->id & NO_BUFFER) {
		if (!move_in(images[k])) break;
		tell_moves(++moves.moved_in);
	}
}

static const struct hgl_backend gpu = { "Adreno 200", gpu_submit, gpu_image, gpu_settle };

const struct hgl_backend *hgl_gpu_open(void)
{
	void *h = dlopen("/System/Library/Frameworks/IOKit.framework/IOKit", RTLD_LAZY);
	void *(*matching)(const char *) = 0;
	port (*find)(port, void *) = 0, *self = (port *) dlsym(RTLD_DEFAULT, "mach_task_self_"), service;
	int (*open)(port, port, uint32_t, port *) = 0, (*release)(port) = 0, r;
	uint64_t out[3] = { 0, 0, 0 };
	uint32_t n = 3;
	if (connection) return &gpu;
	if (h) {
		*(void **) &matching = dlsym(h, "IOServiceMatching");
		*(void **) &find = dlsym(h, "IOServiceGetMatchingService");
		*(void **) &open = dlsym(h, "IOServiceOpen");
		*(void **) &release = dlsym(h, "IOObjectRelease");
		*(void **) &call = dlsym(h, "IOConnectCallMethod");
	}
	if (!matching || !find || !open || !release || !call || !self) { hgl_log("gpu: IOKit functions are missing"); return 0; }
	if (!(service = find(0, matching(HD2GL_SERVICE)))) { hgl_log("gpu: the kernel does not offer it (leo_gl, leo_gpu)"); return 0; }
	r = open(service, *self, 0, &connection);
	release(service);
	if (r) { hgl_log("gpu: not opened, %#x", r); connection = 0; return 0; }
	r = call(connection, HD2GL_CALL_INFO, 0, 0, 0, 0, out, &n, 0, 0);
	if (r || out[0] != HD2GL_INTERFACE || !out[1]) { hgl_log("gpu: other version or given up (%#x, %u, %u)", r, (unsigned) out[0], (unsigned) out[1]); return 0; }
	if (n >= 3 && out[2] >= 64) {           /* this kernel also keeps the figures of the frames */
		hgl_surface_limit = out[2] < HD2GL_MAX_SURFACES ? (unsigned) out[2] : HD2GL_MAX_SURFACES;
		hgl_cost_line = hgl_gpu_log;
	}
	hgl_log("gpu: %u surfaces in a list", hgl_surface_limit);
	return &gpu;
}
