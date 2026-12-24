/* PC test of app/tube.c with real YouTube streams from samples/. Plays with a made-up sound device.
 * host_test PICTURE SOUND OUT-DIR */
#include "../app/tube.c"
#include <stdio.h>
#include <unistd.h>

static int fails;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "ok  " : "FAIL", what); fails += !ok; }

typedef struct { FILE *f; int slow, released, stop; long long bytes; int64_t cut; } file;
static int f_read(void *c, int64_t at, uint8_t *to, int n) {
	file *f = c;
	while (f->cut && at >= f->cut && !f->stop) usleep(5000);                   /* a network that stands still */
	if (f->stop) return -1;
	if (f->slow) usleep(f->slow);
	fseeko(f->f, at, SEEK_SET);
	int r = fread(to, 1, n, f->f);
	f->bytes += r;
	return r;
}
static void f_stop(void *c) { ((file *)c)->stop = 1; }
static void f_release(void *c) { file *f = c; f->released++; }
static tube_source src(file *f, const char *name) {
	memset(f, 0, sizeof *f);
	f->f = fopen(name, "rb");
	if (!f->f) { printf("no %s\n", name); exit(2); }
	fseeko(f->f, 0, SEEK_END);
	int64_t n = ftello(f->f);
	return (tube_source){ f_read, f_stop, f_release, n, f };
}

static void save(const char *dir, const char *name, const tube_picture *p) {
	char path[500];
	snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
	FILE *f = fopen(path, "wb");
	fprintf(f, "P6 %d %d 255\n", p->width, p->height);
	for (int y = 0; y < p->height; y++) for (int x = 0; x < p->width; x++) { const uint8_t *q = p->pixels + y * p->row + 4 * x; fputc(q[2], f); fputc(q[1], f); fputc(q[0], f); }
	fclose(f);
}

/* plays SECONDS of film with a sound device of LEAD frames ahead; gives the number of pictures */
typedef struct { int shown; double worst, first, last, jump; int64_t played; int stalls; } run;
static run play(tube *t, double seconds, int64_t played, const char *dir, const char *name) {
	run r = { 0, 0, -1, 0, 0, played, 0 };
	int16_t pcm[2048];
	const int lead = 24576;
	double begin = wall(), before = -1;
	for (int i = 0; i < 3000 && !tube_ready(t); i++) usleep(2000);
	int64_t given = played;
	/* a made-up time: at most 8 ms a round, so a PC that gives this test no time does not count as a fault of the player */
	double heard = 0, last = wall();
	while (wall() - begin < 4 * seconds + 20) {
		double w = wall(), step = w - last;
		last = w;
		if (step > 0.1) r.stalls++;
		heard += step > 0.008 ? 0.008 : step;
		r.played = played + (int64_t)(heard * tube_rate(t));
		if (r.played > played + seconds * tube_rate(t)) break;
		while (given < r.played + lead) { tube_sound(t, pcm, 1024); given += 1024; }
		double now = tube_clock(t, r.played);
		if (before >= 0 && fabs(now - before) > r.jump) r.jump = fabs(now - before);
		before = now;
		tube_picture p;
		if (tube_take(t, now, &p)) {
			if (r.first < 0) { r.first = p.at; if (dir) save(dir, name, &p); }
			else if (fabs(now - p.at) > r.worst) r.worst = fabs(now - p.at);
			r.last = p.at;
			r.shown++;
			tube_give(t, p.slot);
		}
		if (tube_ended(t)) break;
		usleep(4000);
	}
	return r;
}

static void shapes(void) {
	tube_shape a = tube_fit(640, 360, 1), b = tube_fit(640, 272, 1), c = tube_fit(480, 360, 1), d = tube_fit(360, 640, 1), e = tube_fit(4000, 20, 1);
	check(a.turned && a.h == 480 && a.w == 300, "16:9 is 480 x 300, turned");
	check(b.turned && b.h == 480 && b.w == 228, "2.35:1 is 480 x 228");
	check(c.turned && c.w == 320 && c.h == 384, "4:3 is 384 x 320");
	check(!d.turned && d.w == 300 && d.h == 480, "a standing film is not turned");
	check(e.w >= 8 && e.h <= 480, "a line is no crash");
}

static void colours(void) {                         /* a made-up frame: left red, right blue, top bright; does it land where it should? */
	tube t = { 0 };
	AVFrame *f = av_frame_alloc();
	f->width = 64; f->height = 36; f->format = AV_PIX_FMT_YUV420P;
	av_frame_get_buffer(f, 32);
	for (int y = 0; y < 36; y++) for (int x = 0; x < 64; x++) f->data[0][y * f->linesize[0] + x] = y < 18 ? 235 : 16;
	for (int y = 0; y < 18; y++) for (int x = 0; x < 32; x++) { f->data[1][y * f->linesize[1] + x] = x < 16 ? 90 : 240; f->data[2][y * f->linesize[2] + x] = x < 16 ? 240 : 110; }
	t.shape = tube_fit(64, 36, 1);
	uint8_t *m = malloc(320 * 480 * 4 + 64);
	memset(m, 77, 320 * 480 * 4 + 64);
	check(draw(&t, f, t.shape, m), "draws a small frame");
	int w = t.shape.w, h = t.shape.h;
	/* film x,y -> canvas: row = x, column from the right = y */
	#define AT(fx, fy) (m + ((int)((fx) * h / 64.) * w + (w - 1 - (int)((fy) * w / 36.))) * 4)
	uint8_t *tl = AT(4, 4), *br = AT(60, 32), *bl = AT(4, 32);
	check(tl[2] == 255 && tl[0] < 200 && tl[3] == 255, "top left of the film is at the canvas' top right, bright red");
	check(br[0] > br[2] && br[2] < 40, "bottom right is blue");
	check(bl[2] > 120 && bl[0] < 20, "bottom left is dark red");
	check(m[w * h * 4] == 77, "nothing written behind the picture");
	int hole = 0;
	for (int i = 0; i < w * h; i++) hole += m[4 * i + 3] != 255;
	check(!hole, "every pixel written");
	free(m); free(t.xi); free(t.xf); free(t.work); av_frame_free(&f);
}

int main(int n, char **a) {
	if (n < 4) return 2;
	setvbuf(stdout, NULL, _IONBF, 0);
	av_log_set_level(AV_LOG_ERROR);
	shapes();
	colours();
	file v, s;
	const char *why;
	tube_source sv = src(&v, a[1]), ss = src(&s, a[2]);
	double b = wall();
	tube *t = tube_open(sv, ss, 0, &why);
	printf("open %.3f s, %s; read %lld + %lld bytes\n", wall() - b, why ? why : "ok", v.bytes, s.bytes);
	check(t != NULL, "opens a YouTube picture stream and a sound stream");
	if (!t) return 1;
	printf("length %.2f s, sound %d Hz, canvas %d x %d\n", tube_length(t), tube_rate(t), t->shape.w, t->shape.h);
	run r = play(t, 8, 0, a[3], "start");
	tube_stats st;
	tube_look(t, &st);
	printf("8 s: %d pictures, %.3f..%.3f, worst %.3f s, clock jump %.3f; decode %.2f ms, draw %.2f ms, late %d skipped %d; the PC stood still %d times\n", r.shown, r.first, r.last, r.worst, r.jump, st.decode_ms, st.draw_ms, st.late, st.skipped, r.stalls);
	check(r.shown > 225 && r.shown <= 245, "8 s at 30 pictures/s: nearly all shown");
	check(r.worst < 0.06, "picture and sound at most 60 ms apart");
	check(r.jump < 0.1, "the clock does not jump");

	tube_seek(t, 20);
	r = play(t, 3, 0, a[3], "at20");
	printf("seek 20: first %.3f, last %.3f, %d pictures\n", r.first, r.last, r.shown);
	check(fabs(r.first - 20) < 0.06 && r.last > 22.5, "a jump lands where it should");
	tube_seek(t, 5);
	tube_seek(t, 12.5);
	r = play(t, 2, 0, NULL, NULL);
	check(fabs(r.first - 12.5) < 0.06, "two jumps at once: the last one counts");

	/* the picture's bytes stop: clock stands still, goes on afterwards */
	tube_seek(t, 25);
	v.cut = v.bytes ? 1 : 0;
	v.cut = 900000;
	r = play(t, 25, 0, NULL, NULL);
	tube_look(t, &st);
	double stood = t->now;
	printf("no bytes after 900000: last picture %.2f, clock %.2f, holding %d\n", r.last, stood, st.holding);
	check(st.holding && stood - r.last < 1.0, "without bytes the clock waits");
	v.cut = 0;
	run q = play(t, 3, r.played + 24576, NULL, NULL);
	check(q.shown > 60, "and goes on when they come");

	/* a processor that is too slow: the clock runs on, pictures are left out, no growing delay */
	tube_picture held;
	int have = tube_take(t, 1e9, &held);
	tube_close(t);
	check(v.released == 1 && s.released == 1, "both sources let go once");
	if (have) { held.pixels[0] = 1; tube_give(t, held.slot); }
	check(have, "a picture still held after closing is valid");

	file v2;
	sv = src(&v2, a[2]);                            /* sound given as picture */
	t = tube_open(sv, (tube_source){ 0 }, 0, &why);
	printf("wrong file: %s\n", why ? why : "?");
	check(!t && v2.released == 1, "a file without a picture is refused");
	sv = src(&v2, a[1]);
	t = tube_open(sv, (tube_source){ 0 }, 3, &why);
	check(t != NULL, "a film without sound opens at 3 s");
	r = play(t, 2, 0, NULL, NULL);
	printf("without sound: %d pictures, %.3f..%.3f, worst %.3f, stalls %d\n", r.shown, r.first, r.last, r.worst, r.stalls);
	check(r.shown > 50 && fabs(r.first - 3) < 0.06, "and plays");
	tube_close(t);
	if (n > 4) {                                    /* an ordinary MP4 with both in it, as copied from the PC, to its end */
		file p, q;
		tube_source sp = src(&p, a[4]), sq = src(&q, a[4]);
		t = tube_open(sp, sq, 0, &why);
		check(t != NULL, "an ordinary MP4 opens");
		if (!t) return 1;
		double len = tube_length(t);
		file sf;
		tube_info in;
		uint8_t *px = malloc(120 * 90 * 4 + 16);
		memset(px, 0xA5, 120 * 90 * 4 + 16);
		check(tube_still(src(&sf, a[4]), 120, 90, px, &in), "a still for the list");
		printf("still %d x %d of %d x %d, %.2f s\n", in.w, in.h, in.source_w, in.source_h, in.length);
		int light = 0;
		for (int i = 0; i < in.w * in.h * 4; i += 4) light += px[i + 1];
		printf("mean green of the still: %d\n", light / (in.w * in.h));
		check(light / (in.w * in.h) > 20, "the still is not black");
		check(in.w <= 120 && in.h <= 90 && fabs(in.length - len) < 0.01 && px[120 * 90 * 4] == 0xA5, "its size and length, nothing written behind it");
		free(px);
		printf("length %.2f\n", len);
		check(len > 39 && len < 41, "its length is known");
		tube_seek(t, len - 5);
		r = play(t, 12, 0, NULL, NULL);
		printf("end: %.3f..%.3f, %d pictures\n", r.first, r.last, r.shown);
		check(tube_ended(t) && r.last > len - 0.2, "plays to its last picture and says so");
		tube_close(t);
	}
	printf("%d failed\n", fails);
	return fails != 0;
}
