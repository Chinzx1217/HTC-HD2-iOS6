/* hgl_gpu.c against a kernel that has too few buffers or too little memory. Contents must survive every move; ids stay unique; what a list uses stays put.
   gcc -std=gnu11 -O1 -static -isystem FOLDER-WITH-A-DLFCN.H -o out/buffer_test.exe test/buffer_test.c */
#include <stdio.h>
#include "../engine/hgl_gpu.c"
static struct { uint32_t id, bytes; uint8_t *p; } kb[HD2GL_MAX_BUFFERS];
static uint32_t knext, kcount, kbytes, kfree_pages, refused_calls, bad, checks, drawn_cpu;
static uint64_t clock_us = 1;
uint64_t hgl_now(void) { return clock_us; }
void hgl_cost_time(int w, uint64_t s) { (void) w; (void) s; }
int (*hgl_cost_line)(const char *, unsigned);
unsigned hgl_surface_limit = 64;
void hgl_log(const char *f, ...) { (void) f; }
#define CHECK(x) do { checks++; if (!(x)) { if (bad++ < 10) printf("line %d: %s\n", __LINE__, #x); } } while (0)
static void soft_release(struct hgl_image *i) { free(i->base); free(i); }
struct hgl_image *hgl_soft_image(uint32_t f, uint32_t w, uint32_t h)
{
	static uint32_t n;
	struct hgl_image *i = calloc(1, sizeof(*i));
	i->refs = 1; i->kind = HD2GL_BUFFER; i->id = ++n; i->format = f; i->w = w; i->h = h; i->stride = ((w + 31) & ~31u) * 4; i->bytes = i->stride * h;
	i->release = soft_release; i->base = calloc(1, i->bytes);
	return i;
}
static int fake(port c, uint32_t sel, const uint64_t *in, uint32_t n, const void *s, size_t sb, uint64_t *out, uint32_t *on, void *so, size_t *sn)
{
	uint32_t k, b;
	(void) c; (void) n; (void) s; (void) sb; (void) on; (void) so; (void) sn;
	if (sel == HD2GL_CALL_NEW) {
		b = pages((uint32_t) in[0]);
		for (k = 0; k < HD2GL_MAX_BUFFERS && kb[k].id; k++) ;
		if (k == HD2GL_MAX_BUFFERS || kbytes + b > HD2GL_MAX_BUFFER_BYTES || kfree_pages < (b >> 12) + 256) { refused_calls++; return 5; }
		kb[k].id = ++knext; kb[k].bytes = b; kb[k].p = calloc(1, b); kcount++; kbytes += b; kfree_pages -= b >> 12;
		out[0] = knext; out[1] = (uintptr_t) kb[k].p;
		return 0;
	}
	if (sel == HD2GL_CALL_FREE) {
		for (k = 0; k < HD2GL_MAX_BUFFERS; k++) if (kb[k].id == in[0]) break;
		CHECK(k < HD2GL_MAX_BUFFERS);
		if (k == HD2GL_MAX_BUFFERS) return 1;
		memset(kb[k].p, 0xEE, kb[k].bytes); free(kb[k].p);
		kfree_pages += kb[k].bytes >> 12; kbytes -= kb[k].bytes; kcount--; kb[k].id = 0;
		return 0;
	}
	return 1;
}
static uint32_t seed = 7;
static uint32_t rnd(uint32_t n) { seed = seed * 1103515245u + 12345u; return (seed >> 8) % n; }
static struct hgl_image *pic[600];
static uint32_t mark[600];
static void fill(unsigned k) { uint32_t i, *p = (uint32_t *) (void *) pic[k]->base; mark[k] = rnd(1u << 24); for (i = 0; i < pic[k]->bytes / 4; i++) p[i] = mark[k] + i; }
static int whole(unsigned k) { uint32_t i, *p = (uint32_t *) (void *) pic[k]->base; for (i = 0; i < pic[k]->bytes / 4; i++) if (p[i] != mark[k] + i) return 0; return 1; }
void hgl_image_release(struct hgl_image *i) { if (i && --i->refs == 0) i->release(i); }
static void run(unsigned pictures, uint32_t free_pages, unsigned steps, const char *what)
{
	unsigned s, k, j, a, tries;
	uint32_t cpu = 0, on_gpu = 0, before = refused_calls;
	kfree_pages = free_pages;
	for (s = 0; s < steps; s++) {
		struct hgl_image *use[64];
		unsigned at[64], n = 0;
		int all = 1;
		clock_us += 30000;
		k = rnd(pictures);
		if (pic[k]) { CHECK(whole(k)); hgl_image_release(pic[k]); pic[k] = 0; }
		pic[k] = gpu.image(1, 1 + rnd(200), 1 + rnd(90)); fill(k);
		for (tries = 0; tries < 60 && n < 40; tries++) {
			k = rnd(pictures);
			for (j = 0; j < n && at[j] != k; j++) ;
			if (pic[k] && j == n) { at[n] = k; use[n++] = pic[k]; }
		}
		gpu.settle(use, n);
		for (j = 0; j < n; j++) {
			CHECK(whole(at[j]));
			if (use[j]->id & NO_BUFFER) { all = 0; continue; }
			for (k = 0; k < HD2GL_MAX_BUFFERS && kb[k].id != use[j]->id; k++) ;
			CHECK(k < HD2GL_MAX_BUFFERS && kb[k].p == use[j]->base);
		}
		if (all) on_gpu++; else cpu++;
		if (s % 200) continue;
		for (a = 0; a < pictures; a++) for (k = 0; k < a; k++) if (pic[a] && pic[k]) CHECK(pic[a]->id != pic[k]->id);
		CHECK(have == kcount && have_bytes == kbytes);
	}
	printf("%-28s lists on the GPU %u, by the CPU %u; kernel said no %u; no memory %u, full %u, in %u, out %u\n", what, on_gpu, cpu, refused_calls - before,
	       moves.no_memory, moves.full, moves.moved_in, moves.moved_out);
	drawn_cpu = cpu;
}
int main(void)
{
	unsigned k;
	connection = 1; call = fake;
	run(150, 100000, 4000, "enough of everything"); CHECK(!drawn_cpu && !moves.no_memory && !moves.full);
	run(600, 100000, 6000, "600 pictures, 256 buffers"); CHECK(!drawn_cpu && !moves.no_memory && moves.full);
	for (k = 200; k < 600; k++) if (pic[k]) { hgl_image_release(pic[k]); pic[k] = 0; }
	run(200, 300, 2000, "memory gone"); CHECK(drawn_cpu && moves.no_memory);
	run(200, 100000, 2000, "memory back"); CHECK(drawn_cpu < 40);
	for (k = 0; k < 600; k++) if (pic[k]) { CHECK(whole(k)); hgl_image_release(pic[k]); }
	while (drop_oldest()) ;
	CHECK(!kcount && !kbytes && !have && !have_bytes);
	printf("%u checks, %u failed\n", checks, bad);
	return bad != 0;
}
