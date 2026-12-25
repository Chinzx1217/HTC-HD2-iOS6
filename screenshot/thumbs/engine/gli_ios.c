/*
 * The GL engine for iOS 6.1.6: what OpenGLES.framework (eagl_init), libGFXShared and EAGLContext want from a GLEngine,
 * on top of hgl_core.c. It is /usr/lib/leo-gl; how it gets into backboardd: hand_over at the end.
 *
 * How the three interfaces work, the registration in libGFXShared and the idea of numbered stubs come from
 * forbidden-fruit, userland/gleng (MIT License, Copyright (c) 2026 MintCarasique); see NOTICE. Offsets were checked against 10B500.
 *
 * Nothing is offered unless the environment says HD2_GL=soft (the CPU draws, for comparing) or HD2_GL=gpu (the kernel's driver),
 * and only to backboardd and to our own test program.
 */
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>
#include "hgl.h"

#define EXPORT __attribute__((visibility("default")))
#define RENDERER 0x00020700u                /* driver = id & 0xffff00, device = id & ~0xff */
#define NO_PIXEL_FORMAT 10002
#define NO_CONTEXT 10004
#define BAD_VALUE 10008
#define BAD_ALLOC 10016
#define TEST_PROGRAM "hd2gltest"
/*
 * 0 while there are drawings of QuartzCore that hgl_shader.c does not know (README, "What is recognised"): such a drawing would be
 * missing on the screen. Until then backboardd gets no GL at all and draws everything with Apple's software renderer.
 * HD2_GL_INCOMPLETE=yes lifts this; it is for the emulator, to find out what is still missing.
 */
#ifndef COVERAGE_COMPLETE                    /* tools/build_ios.py --test: 1, only for the emulator's card */
#define COVERAGE_COMPLETE 0
#endif
#define GUARD "/private/var/mobile/Library/Caches/org.htcleo.gl-try"

extern const char *getprogname(void);

/*
 * launchd does not give backboardd the console as stderr, so a line goes three ways: syslog, the kernel's call for the serial line
 * (all lines so far as soon as the service is open), and a piece of memory that starts with a mark and can be found in the emulator's RAM.
 */
static struct { char mark[8]; unsigned used, sent; char text[8000]; } lines = { "HD2GLOG", 0, 0, "" };
static void keep(const char *s)
{
	static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
	unsigned n = (unsigned) strlen(s) + 1;
	pthread_mutex_lock(&lock);
	if (n <= sizeof(lines.text) - lines.used) { memcpy(lines.text + lines.used, s, n); lines.used += n; }
	while (lines.sent < lines.used) {
		n = (unsigned) strlen(lines.text + lines.sent);
		if (hgl_gpu_log(lines.text + lines.sent, n)) break;
		lines.sent += n + 1;
	}
	if (lines.sent && lines.sent == lines.used && lines.used > sizeof(lines.text) / 2) lines.used = lines.sent = 0;
	pthread_mutex_unlock(&lock);
}

void hgl_log(const char *fmt, ...)
{
	char s[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(s, sizeof(s), fmt, ap);
	va_end(ap);
	keep(s);
	syslog(LOG_NOTICE, "hd2gl: %s", s);
	if (!strcmp(getprogname(), TEST_PROGRAM)) printf("  hd2gl: %s\n", s);
	else fprintf(stderr, "hd2gl: %s\n", s);
}

/* ---------------------------------------------------------------- slots without a function: two instructions each that know their number */
__asm__(".text\n.syntax unified\n.arm\n.align 2\n_hgl_stubs:\n.set hgl_slot, 0\n.rept 914\nmovw r12, #hgl_slot\nb _hgl_stub_common\n.set hgl_slot, hgl_slot + 1\n.endr\n"
        "_hgl_stub_common:\npush {r7, lr}\nmov r7, sp\nmov r0, r12\nbl _hgl_stub_hit\nmov r0, #0\nmov r1, #0\npop {r7, pc}\n");
extern const char hgl_stubs[];
__attribute__((used)) void hgl_stub_hit(unsigned slot)
{
	static unsigned char seen[HGL_SLOTS];
	hgl_stats.missing++;
	if (slot < HGL_SLOTS && !seen[slot]) { seen[slot] = 1; hgl_log("slot %u was called and does nothing", slot); }
}
void *hgl_missing(unsigned slot) { return (void *) (hgl_stubs + 8 * slot); }

/* ---------------------------------------------------------------- IOSurfaces */
static struct {
	void *(*lookup)(uint32_t);
	void *(*base)(void *), *(*plane_base)(void *, size_t);
	size_t (*row)(void *), (*plane_row)(void *, size_t), (*planes)(void *), (*size)(void *);
	void (*release)(const void *);
} ios;

static int ios_ready(void)
{
	static int state;
	if (!state) {
		void *h = dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface", RTLD_LAZY);
		void *cf = dlopen("/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation", RTLD_LAZY);
#define GET(lib, field, name) (*(void **) &ios.field = lib ? dlsym(lib, name) : 0)
		state = GET(h, lookup, "IOSurfaceLookup") && GET(h, base, "IOSurfaceGetBaseAddress") && GET(h, plane_base, "IOSurfaceGetBaseAddressOfPlane") &&
		        GET(h, row, "IOSurfaceGetBytesPerRow") && GET(h, plane_row, "IOSurfaceGetBytesPerRowOfPlane") && GET(h, planes, "IOSurfaceGetPlaneCount") &&
		        GET(h, size, "IOSurfaceGetAllocSize") && GET(cf, release, "CFRelease") ? 1 : -1;
		if (state < 0) hgl_log("IOSurface functions are missing");
	}
	return state > 0;
}

static unsigned held;                           /* surfaces we keep alive now */
static void surface_release(struct hgl_image *i) { held--; ios.release(i->owner); free(i); }

/* v: surface id, target, internal format, width, height, format, type, plane, 0 */
static int surface_bind(hgl_context *c, const uint32_t *v)
{
	static int logs;
	struct hgl_image *i = 0;
	void *s = 0;
	uint32_t format = hgl_format(v[5], v[6]), pixel = hd2gl_pixel_bytes(format);
	uint8_t *base, *start;
	size_t row, all;
	if (!pixel || !ios_ready() || !v[3] || !v[4] || v[3] > HD2GL_MAX_SIZE || v[4] > HD2GL_MAX_SIZE || !(s = ios.lookup(v[0]))) goto bad;
	base = (uint8_t *) ios.base(s);
	if (ios.planes(s)) {
		if (v[7] >= ios.planes(s)) goto bad;
		start = (uint8_t *) ios.plane_base(s, v[7]);
		row = ios.plane_row(s, v[7]);
	} else {
		start = base;
		row = ios.row(s);
	}
	all = ios.size(s);
	if (!base || start < base || row > HD2GL_MAX_SIZE * 4 || row < v[3] * pixel || (size_t) (start - base) > all ||
	    all - (size_t) (start - base) < row * (v[4] - 1) + v[3] * pixel || !(i = (struct hgl_image *) calloc(1, sizeof(*i)))) goto bad;
	{
		static uint32_t seen[24][2];            /* each size once */
		unsigned k;
		for (k = 0; k < 24 && seen[k][0] && !(seen[k][0] == (v[3] << 16 | v[4]) && seen[k][1] == (uint32_t) row); k++) ;
		if (k < 24 && !seen[k][0]) {
			seen[k][0] = v[3] << 16 | v[4]; seen[k][1] = (uint32_t) row;
			hgl_log("surface %u: %ux%u, format %u, rows of %u bytes, first at %u", v[0], v[3], v[4], format, (unsigned) row, (unsigned) (start - base));
		}
	}
	i->refs = 1;
	i->kind = HD2GL_IOSURFACE;
	i->id = v[0];
	i->format = format;
	i->w = v[3];
	i->h = v[4];
	i->stride = (uint32_t) row;
	i->base = base;
	i->offset = (uint32_t) (start - base);
	i->bytes = (uint32_t) all;
	i->owner = s;                           /* retained by the lookup: neither the memory nor the id is used again meanwhile */
	i->release = surface_release;
	held++;
	{
		static unsigned binds;
		binds++;
		if (binds > 8 && !(binds & (binds - 1))) hgl_log("surfaces: %u taken so far, %u held now", binds, held);
	}
	return hgl_bind_image(c, v[1], i) ? BAD_VALUE : 0;
bad:
	if (s) ios.release(s);
	if (logs++ < 20) hgl_log("surface %u, %ux%u, format %#x type %#x plane %u: not taken", v[0], v[3], v[4], v[5], v[6], v[7]);
	return BAD_VALUE;
}

/* ---------------------------------------------------------------- libGFXShared: our driver and our device */
static int shared_create(void *device, void **out, int n) { (void) device; (void) n; *out = hgl_share_create(); return *out ? 0 : BAD_ALLOC; }
static int shared_destroy(void *s) { hgl_share_destroy((hgl_share *) s); return 0; }
static int nothing(void) { return 0; }

static int register_driver(void)
{
	static int state;
	char *get = (char *) dlsym(RTLD_DEFAULT, "gfxGetPlugins");
	uint32_t code = (uint32_t) get & ~1u, i;
	void **plugin, **device;
	if (state) return state > 0;
	state = -1;
	/* gfxAddDevice and gfxAddPlugin are not exported. They follow at these distances; look before calling */
	if (!get || *(uint16_t *) (code + 0xD0) != 0xB5B0 || *(uint16_t *) (code + 0x118) != 0xB590) { hgl_log("libGFXShared is not the known one"); return 0; }
	plugin = ((void **(*)(void)) (code + 0x118 + 1))();
	device = ((void **(*)(void)) (code + 0xD0 + 1))();
	if (!plugin || !device) return 0;
	for (i = 280 / 4; i < 760 / 4; i++) plugin[i] = (void *) nothing;
	strcpy((char *) plugin + 4, "HD2GL");
	plugin[264 / 4] = (void *) (RENDERER & 0xFFFF00);
	plugin[268 / 4] = plugin[272 / 4] = (void *) 1;
	plugin[320 / 4] = (void *) shared_create;
	plugin[324 / 4] = (void *) shared_destroy;
	device[4 / 4] = plugin;
	device[8 / 4] = (void *) (RENDERER & ~0xFFu);
	device[12 / 4] = (void *) 1;
	device[16 / 4] = device;
	state = 1;
	return 1;
}

/* ---------------------------------------------------------------- the switch "gpu ios" in the kernel (kernel/IOS6LeoGLSwitch.cpp) */
static int watched, incomplete;
void hgl_report(unsigned kind, unsigned a, unsigned b)
{
	if (watched && !(kind == HGL_REPORT_UNKNOWN && incomplete)) hgl_gpu_report(kind, a, b);
}
static void breaks(void)
{
	static const char *const what[] = { "crash", "stuck", "black", "wrong" };
	const char *s = getenv("HD2_GL_BREAK");
	int i;
	for (i = 0; s && i < 4; i++) if (!strcmp(s, what[i])) { hgl_break = i + 1; hgl_log("on purpose: %s", s); }
	while (hgl_break == HGL_BREAK_STUCK) sleep(60);
}

/* ---------------------------------------------------------------- the end of a frame */
/*
 * QuartzCore ends a frame with -[EAGLContext swapNotification:forTransaction:onLayer:], before it hands the surface to the display, and sends no glFlush
 * then. OpenGLES first asks the display for its number (IOMobileFramebufferGetID, call 7), which our kernel refuses, and drops the notice without a word:
 * the frame would be shown before it is drawn. So the notice comes here directly. The display needs no signal, it shows the surface when it is handed over.
 */
static hgl_context *(*context_of)(void *);
static void frame_ends(void *self, void *selector, void *display, uint32_t transaction, uint32_t layer)
{
	hgl_context *c = context_of(self);
	(void) selector; (void) display; (void) transaction; (void) layer;
	if (c) hgl_flush(c);
}
static int take_frame_end(void)
{
	static int state;
	void *(*class_named)(const char *), *(*selector)(const char *), *(*method_of)(void *, void *), *(*set)(void *, void *), *k, *m;
	if (state) return state > 0;
	state = -1;
	*(void **) &class_named = dlsym(RTLD_DEFAULT, "objc_getClass");
	*(void **) &selector = dlsym(RTLD_DEFAULT, "sel_registerName");
	*(void **) &method_of = dlsym(RTLD_DEFAULT, "class_getInstanceMethod");
	*(void **) &set = dlsym(RTLD_DEFAULT, "method_setImplementation");
	*(void **) &context_of = dlsym(RTLD_DEFAULT, "GLIContextFromEAGLContext");
	if (!class_named || !selector || !method_of || !set || !context_of || !(k = class_named("EAGLContext")) ||
	    !(m = method_of(k, selector("swapNotification:forTransaction:onLayer:")))) { hgl_log("the end of a frame cannot be seen"); return 0; }
	set(m, (void *) frame_ends);
	state = 1;
	return 1;
}

/* ---------------------------------------------------------------- two calls of QuartzCore into IOSurface */
/*
 * IOSurfaceSetTiled: with OpenGL, QuartzCore wants the pages of the screen "tiled" when all of a page is drawn new. Our kernel has only linear surfaces
 * and refuses; QuartzCore then takes a new surface for the page every time instead of the one it has, until there are none left. Whether a surface is
 * tiled concerns only the one who draws it (us: always linear) and the display (ours: always linear), so the answer is yes, and nothing changes.
 *
 * IOSurfaceWrapClientImage: QuartzCore puts a surface around the memory of every picture it draws (each icon, each word). Our kernel has places for 64;
 * when they are gone each further try waits 1.5 s: scrolling Settings stood still. Such memory also starts anywhere in a page, so the GPU could not read
 * it and hgl_align copied it for every frame. With the answer "no" QuartzCore uploads the picture with glTexImage2D, once: into a buffer of the GPU.
 *
 * QuartzCore reaches both through its table of pointers (__la_symbol_ptr); these entries are changed, in this process only.
 */
static int tiled_is_fine(void *surface, int tiled) { (void) surface; (void) tiled; return 0; }
static void *no_wrap(void) { return 0; }
static uint32_t replace_calls(const uint32_t *m, void *real, void *ours)
{
	const uint32_t *c;
	uint32_t k, j, slide = 0, n = 0;
	for (k = 0, c = m + 7; real && k < m[4]; k++, c = (const uint32_t *) (const void *) ((const char *) c + c[1])) {
		if (c[0] != 1) continue;                /* LC_SEGMENT: name at 2, address at 6, number of sections at 12, sections of 17 words from 14 */
		if (!strncmp((const char *) (c + 2), "__TEXT", 16)) slide = (uint32_t) m - c[6];
		for (j = 0; j < c[12]; j++) {
			const uint32_t *s = c + 14 + 17 * j;
			void **p = (void **) (s[8] + slide), **end = (void **) (s[8] + slide + s[9]);
			if ((s[14] & 0xff) != 7 && (s[14] & 0xff) != 6) continue;        /* pointers to functions of others */
			for (; p < end; p++) if (((uint32_t) *p & ~1u) == ((uint32_t) real & ~1u)) { *p = ours; n++; }
		}
	}
	return n;
}
static int take_surface_calls(void)
{
	static int state;
	void *h = dlopen("/System/Library/PrivateFrameworks/IOSurface.framework/IOSurface", RTLD_LAZY), *in = dlsym(RTLD_DEFAULT, "CACurrentMediaTime");
	Dl_info where;
	uint32_t tiled = 0, wraps = 0;
	if (state) return state > 0;
	state = -1;
	if (h && in && dladdr(in, &where) && strstr(where.dli_fname, "QuartzCore") && *(const uint32_t *) where.dli_fbase == 0xfeedface) {
		tiled = replace_calls((const uint32_t *) where.dli_fbase, dlsym(h, "IOSurfaceSetTiled"), (void *) tiled_is_fine);
		wraps = replace_calls((const uint32_t *) where.dli_fbase, dlsym(h, "IOSurfaceWrapClientImage"), (void *) no_wrap);
	}
	hgl_log("QuartzCore: %u places for IOSurfaceSetTiled, %u for IOSurfaceWrapClientImage", tiled, wraps);
	if (tiled && wraps) state = 1;
	return state > 0;
}

/* ---------------------------------------------------------------- the 18 functions eagl_init looks up */
static const struct hgl_backend *backend;

EXPORT void gliInitializeLibrary(void *services, void *flags, int n, void *unused, unsigned options)
{
	const char *mode = getenv("HD2_GL");
	(void) services; (void) flags; (void) n; (void) unused; (void) options;
	hgl_log("loaded by %s, HD2_GL=%s", getprogname(), mode ? mode : "not set");
}
EXPORT void gliTerminateLibrary(void) {}
EXPORT int gliGetVersion(int *major, int *minor, int *gpu)
{
	if (major) *major = 1;
	if (minor) *minor = 0;
	if (gpu) *gpu = 0;
	return 1;
}

EXPORT int gliChoosePixelFormat(void **out, const int *attributes)
{
	const char *mode = getenv("HD2_GL"), *me = getprogname(), *force = getenv("HD2_GL_INCOMPLETE");
	uint32_t *p;
	int test = !strcmp(me, TEST_PROGRAM);
	(void) attributes;
	*out = 0;
	if (!mode || (!test && strcmp(me, "backboardd"))) {
		static int told;
		if (!told++) hgl_log("not offered to %s: not asked for", me);
		return NO_PIXEL_FORMAT;
	}
	incomplete = force && !strcmp(force, "yes");
	if (!test && !COVERAGE_COMPLETE && !incomplete) {
		hgl_log("not offered to backboardd: not everything it draws is known yet");
		return NO_PIXEL_FORMAT;
	}
	if (!backend) {
		if (!strcmp(mode, "soft")) backend = &hgl_soft;
		else if (!strcmp(mode, "gpu")) backend = hgl_gpu_open();
		else hgl_log("HD2_GL=%s: there is no such way to draw", mode);
		if (!backend) return NO_PIXEL_FORMAT;
		watched = !test && hgl_gpu_open();      /* the kernel started us this way and takes us back if nothing good comes */
		if (watched) breaks();
		else if (!test && !hgl_guard_begin(GUARD)) { backend = 0; return NO_PIXEL_FORMAT; }
	}
	if (!test && (!take_frame_end() || !take_surface_calls())) return NO_PIXEL_FORMAT;
	if (!register_driver() || !(p = (uint32_t *) calloc(1, 64))) return NO_PIXEL_FORMAT;
	p[1] = RENDERER;
	((uint8_t *) p)[9] = 1;                 /* accelerated: EAGLSharegroup takes no other */
	*out = p;
	hgl_log("OpenGL ES 2.0 offered to %s, drawn by: %s", me, backend->name);
	return 0;
}
EXPORT int gliDestroyPixelFormat(void *p) { free(p); return 0; }

/* shared: libGFXShared's object, with ours at +296; api: 8 = ES 2.0, 4 = ES 1.1 */
EXPORT int gliCreateContextWithShared(void **out, void *format, char *shared, void **table, void **table2, unsigned api)
{
	hgl_share *s = shared ? *(hgl_share **) (shared + 296) : 0;
	hgl_context *c;
	(void) format;
	*out = 0;
	if (!backend || !s || api != 8) { hgl_log("no context: api %u, shared %p", api, (void *) s); return BAD_VALUE; }
	if (!(c = hgl_create(s, backend))) return BAD_ALLOC;
	hgl_fill_table(table);
	if (table2) hgl_fill_table(table2);
	*out = c;
	return 0;
}
EXPORT int gliDestroyContext(hgl_context *c) { hgl_destroy(c); return 0; }

EXPORT int gliSetInteger(hgl_context *c, int name, const uint32_t *v)
{
	static int logs;
	if (!c) return BAD_VALUE;
	switch (name) {
	case 910: return surface_bind(c, v);
	case 921:                               /* target, upside down? QuartzCore says no */
		if (v[1]) hgl_log("target %#x wants to be drawn upside down: not done", v[0]);
		return 0;
	case 705: hgl_flush(c); return 0;       /* the frame goes to the display */
	}
	if (logs++ < 20) hgl_log("gliSetInteger %d to %#x: nothing done", name, v ? v[0] : 0);
	return 0;
}
EXPORT int gliGetInteger(hgl_context *c, int name, uint32_t *v)
{
	static int logs;
	(void) c;
	if (logs++ < 20) hgl_log("gliGetInteger %d: 0", name);
	if (v) *v = 0;
	return 0;
}
/* eagl_init refuses a file that lacks one of these; QuartzCore does not come here */
#define STUB(name) EXPORT int name(void) { hgl_log(#name ": not there"); return NO_CONTEXT; }
STUB(gliQueryRendererInfo)
STUB(gliDestroyRendererInfo)
STUB(gliCreateContext)
STUB(gliAttachDrawable)
STUB(gliAttachDrawableWithOptions)
STUB(gliGetAttribute)
STUB(gliSetAttribute)
STUB(gliCopyAttributes)
STUB(gliBindViewES)
STUB(gliPresentViewES)

/*
 * A file OpenGLES.framework/GLEngine.bundle/GLEngine is never used: Apple's GLEngine is in the shared cache and dyld prefers that one (it
 * finds no GPU of Apple's, so QuartzCore draws with the CPU). Therefore the kernel's switch names this file in DYLD_INSERT_LIBRARIES of
 * backboardd, and we do before main() what eagl_init would do: fill in its table and say that it has run. Only in the known OpenGLES.
 */
#define INIT_SIZE 600u                      /* eagl_init: 0x32594898 in the cache of 10B500 without slide; EAGLGetVersion is 0x3b8 behind it */
#define INIT_SUM 0xa7891d9au
#define INIT_TO_DATA (0x39604620u - 0x32594898u)

/* the whole word leo_thumbs=1 in the first 255 characters of the boot arguments */
extern int hgl_thumbs;
extern int sysctlbyname(const char *, void *, size_t *, void *, size_t);
static void thumbs_wanted(void)
{
	static const char word[] = "leo_thumbs=1";
	char line[257];
	size_t n = 256, i, k;
	if (sysctlbyname("kern.bootargs", line, &n, 0, 0) || !n || n > 256) return;
	line[n] = 0;
	for (i = 0; line[i]; i++) {
		if (i && line[i - 1] != ' ') continue;
		for (k = 0; word[k] && line[i + k] == word[k]; k++) ;
		if (!word[k] && (line[i + k] == ' ' || (!line[i + k] && i + k < 255))) hgl_thumbs = 1;
	}
	hgl_log("16-bit pictures (thumbnails): %s", hgl_thumbs ? "drawn" : "not drawn, leo_thumbs is not set");
}

__attribute__((constructor)) static void hand_over(void)
{
	static const int wanted[] = { 4, 8, 32, 12, 24, 13, 8, 7, 0, 0 };                       /* eagl_init's own list */
	void *const table[] = {
		(void *) gliChoosePixelFormat, (void *) gliDestroyPixelFormat, (void *) gliQueryRendererInfo, (void *) gliDestroyRendererInfo,
		(void *) gliCreateContext, (void *) gliCreateContextWithShared, (void *) gliDestroyContext, (void *) gliAttachDrawable,
		(void *) gliAttachDrawableWithOptions, (void *) gliSetInteger, (void *) gliGetInteger, (void *) gliGetAttribute, (void *) gliSetAttribute,
		(void *) gliCopyAttributes, (void *) gliGetVersion, (void *) gliBindViewES, (void *) gliPresentViewES };
	uint32_t code, sum = 2166136261u, i;
	volatile uint8_t *done;
	void **plugin, **format, **zone;
	if (!getenv("HD2_GL") || strcmp(getprogname(), "backboardd")) return;
	thumbs_wanted();
	/* An inserted library comes before the others: let dyld initialise OpenGLES, libGFXShared and libGLImage now */
	dlopen("/System/Library/Frameworks/OpenGLES.framework/OpenGLES", RTLD_LAZY);
	gliInitializeLibrary(0, 0, 0, 0, 0);
	zone = (void **) dlsym(RTLD_DEFAULT, "gl_mallocZone");
	if (!zone || !*zone) { hgl_log("libGLImage is not initialised"); return; }                /* libGFXShared would crash */
	if (!(code = (uint32_t) dlsym(RTLD_DEFAULT, "EAGLGetVersion") & ~1u)) { hgl_log("OpenGLES is not loaded"); return; }
	code -= 0x3b8;
	for (i = 0; i < INIT_SIZE; i++) sum = (sum ^ ((const uint8_t *) code)[i]) * 16777619u;
	if (sum != INIT_SUM) { hgl_log("OpenGLES is not the known one"); return; }
	done = (volatile uint8_t *) (code + INIT_TO_DATA);
	plugin = (void **) (code + INIT_TO_DATA + 0x48);
	format = (void **) (code + INIT_TO_DATA + 0x90);
	if (*done || *plugin) { hgl_log("OpenGLES has an engine already"); return; }
	if (gliChoosePixelFormat(format, wanted)) return;                                       /* it has said why */
	for (i = 0; i < sizeof(table) / sizeof(*table); i++) plugin[1 + i] = table[i];
	*plugin = dlopen(0, RTLD_LAZY);
	__sync_synchronize();
	*done = 1;
	hgl_log("OpenGLES uses this engine");
}
