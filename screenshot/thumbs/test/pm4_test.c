/*
 * The command builder on the PC.
 *
 *   pm4_test                 every packet of many lists is read back and every address in it compared with what the list may touch
 *   pm4_test write DIR       lists, commands, memory and the CPU's pictures for tools/emu_gpu.py, which has the emulator's GPU draw them
 */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../engine/hgl.h"
#include "../kernel/hd2gl_pm4.h"

static int bad, checks;
#define OK(x) do { checks++; if (!(x)) { if (bad++ < 40) printf("FAILED line %d: %s\n", __LINE__, #x); } } while (0)
void hgl_log(const char *f, ...) { (void) f; }
void *hgl_missing(unsigned s) { (void) s; return 0; }

#define CMD_WORDS (HD2GL_CMD_BYTES / 4)
#define SURFACES 11
static struct hgl_image image[SURFACES], *images[SURFACES];
static struct hd2gl_vertex vertex[HD2GL_VTX_MAX];
static uint32_t pte[HD2GL_VA_PAGES], cmd[CMD_WORDS], used, base[HD2GL_MAX_SURFACES];
static uint32_t buffer[HD2GL_MAX_BYTES / 4];
static struct hd2gl_view view;
static uint32_t bytes_of(void *who, uint32_t kind, uint32_t id, uint32_t *a) { (void) who; (void) kind; *a = 3; return id < SURFACES ? image[id].bytes : 0; }

/* ---- making lists */
static struct hd2gl_list *L;
static struct hd2gl_surface *LS;
static struct hd2gl_command LC[HD2GL_MAX_COMMANDS];
static struct hd2gl_vertex LV[HD2GL_MAX_VERTICES];
static float LA[HD2GL_MAX_ARGUMENTS][4];
static uint32_t nc, nv, na;
static const uint8_t arguments[HD2GL_PROGRAMS] = HD2GL_PROGRAM_ARGUMENTS;
static float rnd(void) { return (float) (rand() & 0x7fff) / 32768.f; }
static void begin(void) { nc = nv = na = 0; }
static struct hd2gl_command *add(uint32_t op, uint32_t target, uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
	struct hd2gl_command *c = &LC[nc++];
	memset(c, 0, sizeof(*c));
	c->op = (uint8_t) op; c->target = (uint8_t) target; c->x = (uint16_t) x; c->y = (uint16_t) y; c->w = (uint16_t) w; c->h = (uint16_t) h;
	return c;
}
/* a rectangle in pixels of the target, its picture 0..1; a slight slope if wanted */
static void quad(struct hd2gl_command *c, float x, float y, float w, float h, const uint8_t *color, float slope)
{
	static const uint8_t at[6] = { 0, 1, 3, 0, 3, 2 };
	int i, k;
	c->first = nv; c->count = 6;
	for (i = 0; i < 6; i++) {
		struct hd2gl_vertex *v = &LV[nv++];
		float a = at[i] & 1, b = at[i] >> 1;
		memset(v, 0, sizeof(*v));
		v->pos[0] = (x + a * w + b * slope) / image[c->target].w * 2 - 1;
		v->pos[1] = (y + b * h + a * slope) / image[c->target].h * 2 - 1;
		v->pos[2] = 7; v->pos[3] = 1;
		for (k = 0; k < 3; k++) { v->uv[k][0] = a; v->uv[k][1] = b; }
		memcpy(v->color[0], color, 4);
		for (k = 0; k < 4; k++) v->color[1][k] = (uint8_t) (a * 200 + b * 55 + k * 7 > 255 ? 255 : a * 200 + b * 55 + k * 7);
	}
}
static int end(void)
{
	uint32_t i, n, at;
	int r;
	L = (struct hd2gl_list *) buffer;
	memset(L, 0, sizeof(*L));
	L->magic = HD2GL_MAGIC; L->version = HD2GL_VERSION; L->surfaces = SURFACES; L->commands = nc; L->vertices = nv; L->arguments = na;
	LS = (struct hd2gl_surface *) (L + 1);
	for (i = 0; i < SURFACES; i++) {
		LS[i].kind = image[i].kind; LS[i].id = i; LS[i].format = image[i].format; LS[i].offset = image[i].offset;
		LS[i].width = (uint16_t) image[i].w; LS[i].height = (uint16_t) image[i].h; LS[i].stride = image[i].stride;
	}
	n = (uint32_t) (sizeof(*L) + sizeof(*LS) * SURFACES);
	memcpy((char *) buffer + n, LC, nc * sizeof(LC[0])); n += (uint32_t) (nc * sizeof(LC[0]));
	memcpy((char *) buffer + n, LV, nv * sizeof(LV[0])); n += (uint32_t) (nv * sizeof(LV[0]));
	memcpy((char *) buffer + n, LA, na * sizeof(LA[0])); n += (uint32_t) (na * sizeof(LA[0]));
	L->bytes = n;
	r = hd2gl_check(buffer, n, bytes_of, 0, &view, &at);
	if (r) { printf("list: rule %d at %u\n", r, at); return r; }
	return 0;
}
static void surfaces(void)
{
	static const struct { uint32_t f, w, h, more; } s[SURFACES] = {
		{ HD2GL_BGRA8, 320, 480, 0 }, { HD2GL_BGRA8, 45, 77, 0 }, { HD2GL_RGBA8, 200, 230, 4096 }, { HD2GL_BGRA8, 64, 64, 0 }, { HD2GL_RGBA8, 37, 21, 0 },
		{ HD2GL_A8, 50, 33, 0 }, { HD2GL_RGB565, 40, 40, 0 }, { HD2GL_LA8, 31, 65, 0 }, { HD2GL_ARGB1555, 20, 20, 0 },
		{ HD2GL_RGBA8, 320, 480, 0 }, { HD2GL_RGBA8, 80, 120, 0 } };        /* the serial command "gpu show" */
	struct hd2gl_space sp;
	uint32_t i, k, physical = 0x02000000;
	sp.pte = pte;
	sp.next = HD2GL_SURFACE_VA; hd2gl_space_reset(&sp);
	for (i = 0; i < SURFACES; i++) {
		struct hgl_image *m = &image[i];
		uint32_t px = hd2gl_pixel_bytes(s[i].f);
		m->refs = 1; m->kind = i == 3 ? HD2GL_IOSURFACE : HD2GL_BUFFER; m->id = i; m->format = s[i].f; m->w = s[i].w; m->h = s[i].h; m->offset = s[i].more;
		m->stride = (s[i].w + 31u & ~31u) * px; m->bytes = m->offset + m->stride * m->h;
		m->base = (uint8_t *) malloc(m->bytes);
		for (k = 0; k < m->bytes; k++) m->base[k] = (uint8_t) (rand() >> 4);
		images[i] = m;
		base[i] = hd2gl_space_take(&sp, m->bytes);
		OK(base[i]);
		for (k = 0; k < m->bytes; k += 4096) { OK(hd2gl_space_page(&sp, base[i] + k, physical, 3) == 0); physical += 8192; }     /* never next to each other */
	}
}

/* ---- reading commands back */
static int mapped(uint32_t va, uint32_t n)
{
	uint32_t p;
	if (va < HD2GL_SURFACE_VA || n > HD2GL_VA_END - va) return 0;
	for (p = va & ~4095u; p < va + n; p += 4096) if (!(pte[(p - HD2GL_VA_BASE) >> 12] & 3)) return 0;
	return 1;
}
static uint32_t reg[0x3000], konst[0x20000], loaded[2][HD2GL_CODE_WORDS], length[2], draws;
static void on_draw(uint32_t init, uint32_t vertices)
{
	uint32_t shape = init & 63, count = init >> 16, a = konst[0x1009c] & ~3u, n = konst[0x1009d], i, w, h, texels = 0;
	draws++;
	OK((konst[0x1009c] & 3) == 3 && !(n & 3) && n == count * 48 && a >= HD2GL_VTX_VA && a - HD2GL_VTX_VA + n <= vertices * 48);
	OK((init >> 6 & 3) == 2 && (init & 0xff00) == 0 && (shape == 4 || shape == 8) && reg[0x100] == count - 1 && !reg[0x101] && !reg[0x102]);
	OK(length[0] && length[1]);
	/* textures the program reads: every fetch in every clause names its unit */
	for (i = 0; i < length[1] / 3 * 2 && i < 12; i++) {
		uint32_t c = i / 2 * 3, low = i & 1 ? loaded[1][c + 1] >> 16 | loaded[1][c + 2] << 16 : loaded[1][c], high = i & 1 ? loaded[1][c + 2] >> 16 : loaded[1][c + 1] & 0xffff, k;
		if (high >> 12 != 1 && high >> 12 != 2) { if (high >> 12 == 2) break; continue; }
		OK((low >> 12 & 15) <= 6 && ((low & 511) + (low >> 12 & 15)) * 3 <= length[1]);
		for (k = 0; k < (low >> 12 & 15); k++) if (low >> (16 + 2 * k) & 1) {
			uint32_t unit = loaded[1][((low & 511) + k) * 3] >> 20 & 31;
			OK(unit < 3);
			if (unit + 1 > texels) texels = unit + 1;
		}
		if (high >> 12 == 2) break;
	}
	for (i = 0; i < texels; i++) {
		static const uint8_t px[64] = { [2] = 1, [3] = 2, [4] = 2, [6] = 4, [10] = 2 };
		const uint32_t *t = &konst[0x10000 + 6 * i];
		uint32_t b = px[t[1] & 63], pitch = (t[0] >> 22 & 511) * 32;
		w = (t[2] & 8191) + 1; h = (t[2] >> 13 & 8191) + 1;
		OK(b && pitch >= w && !(t[0] & 3) && !(t[0] >> 31) && t[4] == 0 && t[5] == 1u << 9);
		OK(mapped(t[1] & ~4095u, pitch * b * (h - 1) + w * b));
	}
	w = reg[0x82] & 0x7fff; h = reg[0x82] >> 16;
	OK(w <= reg[0] && h * reg[0] * 4 <= 0x40000 && reg[1] == 5 && w <= (reg[0xf] & 0x7fff) && h <= reg[0xf] >> 16);
	if (reg[0x208] == 6) {          /* into memory */
		uint32_t to = reg[0x319], pitch = reg[0x31a] * 32, y = reg[0x31c] >> 13;
		OK(shape == 8 && !(to & 4095) && !reg[0x318] && reg[0x31b] == 0x3c058 && !(reg[0x31c] & 0x1fff) && !(y & 31) && pitch == reg[0]);
		OK(mapped(to + y * pitch * 4, (h - 1) * pitch * 4 + w * 4));
	} else OK(reg[0x208] == 4 && shape == 4);
}
static void walk(const uint32_t *c, uint32_t n, uint32_t vertices)
{
	uint32_t i = 0, k;
	draws = 0;
	while (i < n) {
		uint32_t h = c[i++], count = (h >> 16 & 0x3fff) + 1, op = h >> 8 & 127;
		const uint32_t *p = &c[i];
		OK(i + count <= n);
		if (i + count > n) return;
		i += count;
		if (!(h >> 30)) { OK(count == 1 && (h & 0x7fff) == 0xe00 && p[0] == 1); continue; }
		OK(h >> 30 == 3);
		switch (op) {
		case 0x2d:
			for (k = 1; k < count; k++) {
				uint32_t at = p[0] + k - 1;
				if (at >> 16 == 4) { at &= 0xffff; OK(at < 0x400); reg[at & 0x3ff] = p[k]; }
				else { OK((at >= 0x10000 && at < 0x10012) || at == 0x1009c || at == 0x1009d || (at >= 0x480 && at < 0x4a8)); konst[at & 0x1ffff] = p[k]; }
			}
			break;
		case 0x2b:
			OK(p[0] < 2 && p[1] == count - 2 && p[1] <= HD2GL_CODE_WORDS);
			memcpy(loaded[p[0] & 1], p + 2, p[1] * 4); length[p[0] & 1] = p[1];
			break;
		case 0x22: OK(count == 2 && !p[0]); on_draw(p[1], vertices); break;
		case 0x26: OK(count == 1); break;
		case 0x46: OK(count == 1 && p[0] == 6); break;
		case 0x52: OK(count == 4 && p[0] == 0x5d0 && p[2] == 0x1000); break;
		default: OK(!"a packet nobody meant");
		}
	}
}

static const uint8_t white[4] = { 255, 255, 255, 255 };
/* the list of the serial command "gpu show": over the border between two strips, one texel per pixel */
static void show(void)
{
	static const uint8_t pink[4] = { 255, 128, 16, 255 };
	struct hd2gl_command *c;
	begin();
	memcpy(add(HD2GL_CLEAR, 9, 0, 0, 320, 480)->color, "\x20\x40\x60\xff", 4);
	c = add(HD2GL_DRAW, 9, 0, 0, 320, 480); c->program = HD2GL_P_COLOR; quad(c, 40, 60, 240, 360, pink, 0);
	c = add(HD2GL_DRAW, 9, 0, 0, 320, 480); c->program = HD2GL_P_TEX; c->unit[0].surface = 10; quad(c, 120, 180, 80, 120, white, 0);
}
#define EACH 25                                 /* so many programs; first every one of them alone */
/* a picture over everything, larger than the target, then something half transparent: the old picture must not be fetched, and not be missed */
static void cover(void)
{
	struct hd2gl_command *c;
	begin();
	c = add(HD2GL_DRAW, 0, 0, 0, 320, 480); c->program = HD2GL_P_TEX; c->unit[0].surface = 9; c->unit[0].filter = 0x11; quad(c, -4, 0, 330, 480.5f, white, 0);
	c = add(HD2GL_DRAW, 0, 30, 50, 200, 300); c->program = HD2GL_P_COLOR; c->blend = 1; c->src = HD2GL_F_ONE; c->dst = HD2GL_F_1_SRCA; quad(c, 0, 0, 320, 480, (const uint8_t *) "\x20\x40\x60\x80", 0);
}
/* how many draws one full-screen quad takes, by how much it is wrong: 2 per strip (it, and the copy into memory) or 3 (the old picture, too) */
static uint32_t cost(int how)
{
	struct hd2gl_command *c;
	begin();
	c = add(HD2GL_DRAW, 0, 0, how == 6 ? 1 : 0, 320, how == 6 ? 479 : 480); c->program = HD2GL_P_COLOR; c->blend = how == 1;
	quad(c, how == 2 ? .01f : 0, 0, how == 3 ? 319.99f : 330, 480, white, how == 4 ? .01f : 0);
	if (how == 5) LV[5] = LV[4];                     /* half of it is missing */
	if (how == 7) LV[2].pos[3] = 2;
	(void) end();
	if (hd2gl_pm4_build(&view, base, HD2GL_VTX_VA, vertex, cmd, CMD_WORDS, &used)) return 0;
	walk(cmd, used, HD2GL_VTX_EXTRA + nv);
	return draws;
}
/* something of everything; deterministic for a given srand */
static void scene(int round)
{
	static const uint8_t programs[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 19, 20, 22, 12, 21, 23, 24, 25, 28, 29, 31, 34 }, units[HD2GL_PROGRAMS] = HD2GL_PROGRAM_UNITS;
	uint32_t i, n = round < EACH ? 1 : 1 + (uint32_t) rand() % 40, k;
	begin();
	if (round < EACH) memcpy(add(HD2GL_CLEAR, 0, 0, 0, 320, 480)->color, "\x10\x80\xf0\xc0", 4);
	for (i = 0; i < n; i++) {
		uint32_t t = round < EACH ? 0 : (uint32_t) rand() % 4, x = (uint32_t) rand() % image[t].w, y = (uint32_t) rand() % image[t].h;
		struct hd2gl_command *c;
		uint8_t col[4];
		for (k = 0; k < 4; k++) col[k] = (uint8_t) (rand() >> 4);
		if (round < EACH) x = y = 0;
		c = add(round >= EACH && rand() % 5 == 0 ? HD2GL_CLEAR : HD2GL_DRAW, t, x, y, round < EACH ? 320 : 1 + (uint32_t) rand() % (image[t].w - x), round < EACH ? 480 : 1 + (uint32_t) rand() % (image[t].h - y));
		memcpy(c->color, col, 4);
		if (c->op == HD2GL_CLEAR) continue;
		c->program = programs[round < EACH ? round : rand() % EACH];
		c->blend = (uint8_t) (rand() & 1); c->src = (uint8_t) (rand() % HD2GL_FACTORS); c->dst = (uint8_t) (rand() % HD2GL_FACTORS); c->equation = (uint8_t) (rand() % 3 ? 0 : rand() % 5);
		c->argument = na; c->arguments = arguments[c->program];
		for (k = 0; k < c->arguments; k++, na++) {
			LA[na][0] = rnd(); LA[na][1] = rnd(); LA[na][2] = rnd(); LA[na][3] = rnd();
			if (c->program >= HD2GL_P_TAPS4) { LA[na][0] = (LA[na][0] - .5f) / 8; LA[na][1] = (LA[na][1] - .5f) / 8; LA[na][2] /= (float) c->arguments / 2; LA[na][3] = 0; }
			else if (c->program >= HD2GL_P_MATRIX3) { uint32_t q; for (q = 0; q < 4; q++) LA[na][q] = LA[na][q] * 1.5f - .5f; }
		}
		for (k = 0; k < units[c->program]; k++) {
			do c->unit[k].surface = (uint8_t) (round < EACH ? 3 + rand() % 5 : rand() % SURFACES); while (c->unit[k].surface == t);
			c->unit[k].swizzle = (uint8_t) (rand() % 3 ? 0 : rand() % HD2GL_SWIZZLES);
			c->unit[k].filter = (uint8_t) (rand() & 1 ? 0x11 : 0);
			c->unit[k].wrap = (uint8_t) (rand() % 3 | rand() % 3 << 4);
		}
		if (round < EACH) quad(c, 10, 20, 300, 440, col, 0);
		else quad(c, rnd() * 100 - 20, rnd() * 200 - 20, rnd() * 400, rnd() * 500, rand() & 1 ? white : col, rand() % 3 ? 0 : rnd() * 40 - 20);
	}
}

static void save(const char *dir, const char *name, int n, const void *p, size_t bytes)
{
	char path[600];
	FILE *f;
	if (n >= 0) snprintf(path, sizeof(path), "%s/%s%03d.bin", dir, name, n); else snprintf(path, sizeof(path), "%s/%s.bin", dir, name);
	f = fopen(path, "wb");
	if (!f || fwrite(p, 1, bytes, f) != bytes) { printf("cannot write %s\n", path); exit(1); }
	fclose(f);
}

/*
 * The hardware keeps corners in sixteenths of a pixel, the CPU path in floats. At an edge, or between two texels of a noisy picture, that
 * can change a pixel completely. So the CPU draws the list several times with every corner moved by up to 1/16 pixel (equal corners alike);
 * lowest and highest value of every byte are saved, and the GPU has to be between them.
 */
#define MOVES 200
static const int drawn[5] = { 0, 1, 2, 3, 9 };
static void between(const char *dir, int round)
{
	static const char *low[5] = { "la", "lb", "lc", "ld", "le" }, *high[5] = { "ha", "hb", "hc", "hd", "he" };
	struct hd2gl_vertex *v = (struct hd2gl_vertex *) ((char *) buffer + ((const char *) view.vertex - (const char *) buffer)), *keep = malloc(nv * sizeof(*v) + 1);
	uint8_t *old[5], *lo[5], *hi[5];
	uint32_t i, j, k, n;
	memcpy(keep, v, nv * sizeof(*v));
	for (k = 0; k < 5; k++) {
		n = image[drawn[k]].bytes; old[k] = malloc(n); lo[k] = malloc(n); hi[k] = malloc(n);
		memcpy(old[k], image[drawn[k]].base, n); memset(lo[k], 255, n); memset(hi[k], 0, n);
	}
	for (j = 0; j <= MOVES; j++) {
		memcpy(v, keep, nv * sizeof(*v));
		for (i = 0; j && i < nc; i++) {
			uint32_t a;
			for (a = 0; LC[i].op == HD2GL_DRAW && a < LC[i].count; a++) {
				uint32_t b[2], h;
				struct hd2gl_vertex *q = &v[LC[i].first + a];
				memcpy(b, q->pos, 8);
				h = (b[0] * 2654435761u ^ b[1] * 2246822519u) + j * 3266489917u; h ^= h >> 15; h *= 668265263u; h ^= h >> 13;
				q->pos[0] += ((float) (h & 255) / 127.5f - 1) / 16 * 2 / image[LC[i].target].w;
				q->pos[1] += ((float) (h >> 8 & 255) / 127.5f - 1) / 16 * 2 / image[LC[i].target].h;
			}
		}
		for (k = 0; k < 5; k++) memcpy(image[drawn[k]].base, old[k], image[drawn[k]].bytes);
		OK(hgl_soft_submit(buffer, L->bytes, images) == 0);
		for (k = 0; k < 5; k++) for (i = 0; i < image[drawn[k]].bytes; i++) {
			uint8_t x = image[drawn[k]].base[i];
			if (x < lo[k][i]) lo[k][i] = x;
			if (x > hi[k][i]) hi[k][i] = x;
		}
	}
	memcpy(v, keep, nv * sizeof(*v));
	for (k = 0; k < 5; k++) {
		memcpy(image[drawn[k]].base, old[k], image[drawn[k]].bytes);
		save(dir, low[k], round, lo[k], image[drawn[k]].bytes); save(dir, high[k], round, hi[k], image[drawn[k]].bytes);
		free(old[k]); free(lo[k]); free(hi[k]);
	}
	free(keep);
}

int main(int argc, char **argv)
{
	struct hd2gl_code v, p;
	int r, round, refused = 0, built = 0, write = argc == 3 && !strcmp(argv[1], "write");
	uint32_t i, k, total = 0, most = 0, vertices;
	srand(3);
	surfaces();
	/* the fill program of the kernel's own test, in the words that were written there by hand */
	hd2gl_vertex_code(&v, 0, 0);
	OK(v.words == 3 * 3 + 8 * 3 && v.registers == 4);
	OK(v.word[9] == 0x19a81000 && (v.word[2] >> 16) == 0xc200 && v.word[9 + 12] == 0xc80f803e && v.word[9 + 14] == 0xc2010100);
	OK(hd2gl_pixel_code(&p, 0) == 0 && p.words == 6 && p.word[1] == 0x1001c400 && p.word[2] == 0x20000002);
	for (i = 0; i < HD2GL_PROGRAMS; i++) OK((hd2gl_pixel_code(&p, i) == 0) == (((const uint8_t[]) HD2GL_PROGRAM_UNITS)[i] < 4) && p.words <= HD2GL_CODE_WORDS);
	OK(hd2gl_pixel_code(&p, 99) == -1);
	/* the lists count on what init leaves behind: drawing goes into the GPU's memory. Read it there, do not assume it */
	k = hd2gl_pm4_init(cmd, CMD_WORDS);
	for (i = 0; i + 2 < k; i++) if (cmd[i] == 0xc0012d00 && cmd[i + 1] == 0x40208) reg[0x208] = cmd[i + 2];
	OK(k && reg[0x208] == 4);
	if (write) {
		uint32_t n = hd2gl_pm4_init(cmd, CMD_WORDS), size[SURFACES * 2];
		OK(n);
		save(argv[2], "init", -1, cmd, n * 4);
		save(argv[2], "pte", -1, pte, sizeof(pte));
		for (i = 0; i < SURFACES; i++) { size[2 * i] = base[i]; size[2 * i + 1] = image[i].bytes; save(argv[2], "before", (int) i, image[i].base, image[i].bytes); }
		save(argv[2], "surfaces", -1, size, sizeof(size));
	}
	for (round = 0; round < (write ? EACH + 47 : 3000); round++) {
		srand(1000u + (unsigned) round);
		if (round == EACH + 45) show(); else if (round == EACH + 46) cover(); else scene(round);
		if (end()) { bad++; break; }
		r = hd2gl_pm4_build(&view, base, HD2GL_VTX_VA, vertex, cmd, CMD_WORDS, &used);
		if (r) { refused++; OK(r == HD2GL_PM4_ROOM); continue; }
		built++;
		for (i = vertices = 0; i < nc; i++) vertices += LC[i].op == HD2GL_CLEAR ? 6 : 0;
		vertices += HD2GL_VTX_EXTRA + nv;
		walk(cmd, used, vertices);
		total += draws;
		if (used > most) most = used;
		if (write) {
			save(argv[2], "cmd", round, cmd, used * 4);
			save(argv[2], "vtx", round, vertex, vertices * 48);
			between(argv[2], round);
			OK(hgl_soft_submit(buffer, L->bytes, images) == 0);
			for (k = 0; k < 4; k++) save(argv[2], k == 0 ? "a" : k == 1 ? "b" : k == 2 ? "c" : "d", round, image[k].base, image[k].bytes);
			save(argv[2], "e", round, image[9].base, image[9].bytes);
		}
	}
	if (!write) {
		OK(cost(0) == 6);
		for (i = 1; i < 8; i++) OK(cost((int) i) == (i == 6 ? 7 : 9));       /* 6: only its first line is missing, so only the first strip */
		/* too little room must be noticed, not written over */
		scene(EACH + 4); (void) end();
		cmd[100] = 0x12345678;
		OK(hd2gl_pm4_build(&view, base, HD2GL_VTX_VA, vertex, cmd, 100, &used) == HD2GL_PM4_ROOM && !used && cmd[100] == 0x12345678);
		LS[3].stride = 64 * 4 + 4; OK(hd2gl_pm4_can(&view) == HD2GL_PM4_PITCH); LS[3].stride = 256;
		LS[2].offset = 64; OK(hd2gl_pm4_can(&view) == HD2GL_PM4_BASE);
		/* changed lists: whatever passes the check must still give only good addresses */
		for (round = 0; round < 20000; round++) {
			static uint32_t copy[HD2GL_MAX_BYTES / 4];
			uint32_t n, at;
			if (round % 200 == 0) { srand(5000u + (unsigned) round); scene(EACH + round); (void) end(); memcpy(copy, buffer, L->bytes); }
			n = ((struct hd2gl_list *) copy)->bytes;
			memcpy(buffer, copy, n);
			for (k = 0; k < 3; k++) ((uint8_t *) buffer)[32 + (((uint32_t) rand() << 15 | (uint32_t) rand()) % (n - 32))] = (uint8_t) rand();
			if (hd2gl_check(buffer, n, bytes_of, 0, &view, &at) || hd2gl_pm4_build(&view, base, HD2GL_VTX_VA, vertex, cmd, CMD_WORDS, &used)) { refused++; continue; }
			built++;
			walk(cmd, used, HD2GL_VTX_MAX);
		}
	}
	printf("%d lists built, %d refused, %u draws, longest %u words; %d checks, %d failed\n", built, refused, total, most, checks, bad);
	return bad != 0;
}
