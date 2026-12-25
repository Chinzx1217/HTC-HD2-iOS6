/* tube.c: see tube.h. Own code; FFmpeg (LGPL 2.1) is used as a library. */
#include "tube.h"
#include "hd2vdec.h"
#include "index.h"
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#ifdef __APPLE__
#include <mach/mach.h>
#endif
#ifdef __ARM_NEON__
#include <arm_neon.h>
#endif

enum {
	SLOTS = 12,                                     /* 12 x 576 KB; some are held by the screen */
	READY = 6,                                      /* pictures there before it starts */
	IO_BYTES = 32768,
	MARKS = 64,                                     /* pieces of the sound's time line */
	LINES = 8,                                      /* lines turned at once: 8 x 480 x 4 = 15 KB, stays in the first cache */
};

typedef struct {                                    /* one of the two inputs */
	tube_source src;
	int64_t pos;
	AVIOContext *io;
	AVFormatContext *f;
	AVStream *st;
	AVCodecContext *dec;
	double origin;                                  /* start time of the file, taken off */
	mp4_index *x;                                   /* not NULL: the samples come from here, F only knows the settings */
	int track, odd;
	int64_t n;                                      /* the next sample */
	const uint8_t *head;                            /* what F reads then */
	int head_bytes;
} input;

typedef struct { int64_t from; double at; int moving; } mark;

volatile int tube_whole;

struct tube {
	input v, a;
	mp4_index *x;
	pthread_mutex_t lock;
	pthread_cond_t wake;
	pthread_t vt, at;
	int v_on, a_on, quit, refs;
	int serial, v_serial, a_serial;                 /* a seek raises serial; the threads follow */
	double target;                                  /* of the last seek */

	/* pictures */
	uint8_t *mem[SLOTS];
	int state[SLOTS];                               /* 0 free, 1 ready, 2 outside, 3 being drawn */
	double when[SLOTS];
	tube_shape shape, as[SLOTS];                    /* now; of each picture */
	int bars;                                       /* rows above and below that the server has painted black, 0 = none */
	int side;
	double pa;                                      /* of the source's pixels */
	int v_end, v_wait, any;                         /* v_wait: the picture thread waits for bytes */
	double wait_since, now, last_drawn;
	tube_stats s;
	double decode_sum, draw_sum;
	int timed, drawn;
	int xw, xh, xs, coeff;                          /* tables below are for this source size */
	short *xi;
	uint8_t *xf, *work;
	hd2vdec *dsp;                                   /* the picture thread's: the film is decoded by the DSP; NULL = by FFmpeg */
	int dsp_later;                                  /* key pictures at which to ask again: the sound has not run yet in this start */
	double dsp_from;                                /* after a change of the decoder: up to here it was shown already */

	/* sound: a ring of stereo frames */
	int16_t *pcm;
	int rate, cap, head, count, a_end;
	double head_at;                                 /* film time of the ring's first frame */
	mark marks[MARKS];
	int nmarks;
	int64_t filled;
	int hold, over;                                 /* over: the last of the sound has been given out */
	double over_at;
};

static double wall(void) {
	struct timeval t;
	gettimeofday(&t, NULL);
	return t.tv_sec + t.tv_usec * 1e-6;
}

static double spent(void) {                         /* processor time of this thread */
#ifdef __APPLE__
	thread_basic_info_data_t i;
	mach_msg_type_number_t n = THREAD_BASIC_INFO_COUNT;
	mach_port_t me = mach_thread_self();
	kern_return_t k = thread_info(me, THREAD_BASIC_INFO, (thread_info_t)&i, &n);
	mach_port_deallocate(mach_task_self(), me);
	return k ? wall() : i.user_time.seconds + i.system_time.seconds + (i.user_time.microseconds + i.system_time.microseconds) * 1e-6;
#else
	return wall();
#endif
}

/* ---- bytes ---- */
static int io_read(void *o, uint8_t *to, int n) {
	input *in = o;
	if (in->x) {
		if (n > in->head_bytes - in->pos) n = (int)(in->head_bytes - in->pos);
		if (n <= 0) return AVERROR_EOF;
		memcpy(to, in->head + in->pos, n);
		in->pos += n;
		return n;
	}
	int got = in->src.read(in->src.ctx, in->pos, to, n);
	if (got > 0) in->pos += got;
	return got > 0 ? got : got == 0 ? AVERROR_EOF : AVERROR(EIO);
}
static int64_t io_seek(void *o, int64_t to, int how) {
	input *in = o;
	if (in->x && how & AVSEEK_SIZE) return in->head_bytes;
	if (how & AVSEEK_SIZE) return in->src.size > 0 ? in->src.size : -1;
	how &= ~AVSEEK_FORCE;
	if (how == SEEK_CUR) to += in->pos;
	else if (how == SEEK_END) { if (in->src.size <= 0) return -1; to += in->src.size; }
	if (to < 0) return -1;
	return in->pos = to;
}

static void clear(input *in) {
	const tube_source s = in->src;
	if (in->dec) avcodec_free_context(&in->dec);
	if (in->f) avformat_close_input(&in->f);
	if (in->io) { av_freep(&in->io->buffer); avio_context_free(&in->io); }
	memset(in, 0, sizeof *in);
	in->src = s;
}

static void shut(input *in) {
	clear(in);
	if (in->src.release) in->src.release(in->src.ctx);
	memset(in, 0, sizeof *in);
}

static int next_packet(input *in, AVPacket *p) {
	if (!in->x) return av_read_frame(in->f, p);
	mp4_sample s;
	const int r = index_sample(in->x, in->track, in->n, &s);
	if (r <= 0) { in->odd |= r == -2; return r ? AVERROR(EIO) : AVERROR_EOF; }
	const int e = av_new_packet(p, s.bytes);
	if (e < 0) return e;
	for (int have = 0; have < s.bytes;) {
		const int k = in->src.read(in->src.ctx, s.at + have, p->data + have, s.bytes - have);
		if (k <= 0) { av_packet_unref(p); return AVERROR(EIO); }
		have += k;
	}
	p->pts = p->dts = s.time;
	if (!in->track && index_reorders(in->x) && !index_order(in->x, p->data, s.bytes, in->n, &p->pts)) { in->odd = 1; av_packet_unref(p); return AVERROR(EIO); }
	p->pos = s.at;
	p->stream_index = in->st->index;
	if (s.key) p->flags |= AV_PKT_FLAG_KEY;
	in->n++;
	return 0;
}

static const char *open_input(input *in, enum AVMediaType kind) {
	uint8_t *buf = av_malloc(IO_BYTES);
	if (in->x) {
		in->track = kind == AVMEDIA_TYPE_AUDIO;
		in->head = index_head(in->x, &in->head_bytes);
	}
	in->io = buf ? avio_alloc_context(buf, IO_BYTES, 0, in, io_read, NULL, io_seek) : NULL;
	if (!in->io) { av_free(buf); return "no memory"; }
	in->f = avformat_alloc_context();
	if (!in->f) return "no memory";
	in->f->pb = in->io;
	in->f->flags |= AVFMT_FLAG_CUSTOM_IO;
	if (avformat_open_input(&in->f, NULL, NULL, NULL) < 0) { in->f = NULL; return "the file cannot be read"; }
	int i = av_find_best_stream(in->f, kind, -1, -1, NULL, 0);
	const AVCodecParameters *p = i >= 0 ? in->f->streams[i]->codecpar : NULL;
	if (!p || (kind == AVMEDIA_TYPE_VIDEO ? p->width <= 0 : p->sample_rate <= 0)) {     /* MP4 says it all in its head; others have to be looked into */
		in->f->probesize = 1 << 20;
		avformat_find_stream_info(in->f, NULL);
		i = av_find_best_stream(in->f, kind, -1, -1, NULL, 0);
	}
	if (i < 0) return kind == AVMEDIA_TYPE_VIDEO ? "no picture in this file" : "no sound in this file";
	for (unsigned n = 0; n < in->f->nb_streams; n++) if ((int)n != i) in->f->streams[n]->discard = AVDISCARD_ALL;
	in->st = in->f->streams[i];
	in->origin = in->f->start_time != AV_NOPTS_VALUE ? in->f->start_time / (double)AV_TIME_BASE : 0;
	const AVCodec *c = avcodec_find_decoder(in->st->codecpar->codec_id);
	if (!c) return kind == AVMEDIA_TYPE_VIDEO ? "this kind of picture is not supported" : "this kind of sound is not supported";
	in->dec = avcodec_alloc_context3(c);
	if (!in->dec || avcodec_parameters_to_context(in->dec, in->st->codecpar) < 0) return "no memory";
	in->dec->thread_count = 1;
	if (in->x && !in->track && index_reorders(in->x) && in->dec->has_b_frames < 2) in->dec->has_b_frames = 2;
	in->dec->pkt_timebase = in->st->time_base;
	in->dec->flags2 |= AV_CODEC_FLAG2_FAST;
	return avcodec_open2(in->dec, c, NULL) < 0 ? "the decoder does not start" : NULL;
}

/* ---- picture: YUV 4:2:0 -> BGRA, scaled, turned as the phone lies ----
 * The canvas is stretched 1.5 x 1.667 to the panel, so a film of 16:9 is 480 x 300 there (800 x 450 on the panel). */
tube_shape tube_fit(int w, int h, double pa, int side) {
	tube_shape r;
	double a = (double)w / h * (pa > 0.1 && pa < 10 ? pa : 1), pw, ph;
	r.turned = side;
	if (r.turned) {
		pw = 800; ph = pw / a;
		if (ph > 480) { ph = 480; pw = ph * a; }
		r.h = (int)(pw * 0.6 + 2) & ~3;             /* along the canvas */
		r.w = (int)(ph / 1.5 + 2) & ~3;
	} else {
		ph = 800; pw = ph * a;
		if (pw > 480) { pw = 480; ph = pw / a; }
		r.w = (int)(pw / 1.5 + 2) & ~3;
		r.h = (int)(ph * 0.6 + 2) & ~3;
	}
	if (r.w < 8) r.w = 8;
	if (r.h < 8) r.h = 8;
	return r;
}

static void reshape(tube *t) {                      /* locked, or before the threads run */
	t->shape = tube_fit(t->s.source_w, t->s.source_h - 2 * t->bars, t->pa, t->side);
}

static int tables(tube *t, int sw, int sh, int along) {
	if (t->xi && t->xw == sw && t->xh == sh && t->xs == along) return 1;
	free(t->xi); free(t->xf); free(t->work);
	t->xi = malloc((along + 8) * sizeof *t->xi);
	t->xf = malloc(along + 8);
	t->work = malloc(sw + 64 + 3 * (along + 16) + LINES * along * 4 + 64);
	if (!t->xi || !t->xf || !t->work) { free(t->xi); t->xi = NULL; free(t->xf); t->xf = NULL; free(t->work); t->work = NULL; return 0; }
	for (int x = 0; x < along; x++) {
		int64_t at = ((2 * (int64_t)x + 1) * sw * 128) / along - 128;          /* centre to centre, 1/256 pixel */
		if (at < 0) at = 0;
		int i = (int)(at >> 8), f = (int)(at & 255);
		if (i >= sw - 1) { i = sw - 2; f = 255; }
		t->xi[x] = (short)i;
		t->xf[x] = (uint8_t)f;
	}
	t->xw = sw; t->xh = sh; t->xs = along;
	return 1;
}

/* two rows -> one, F = 0..255 of the second */
static void mix_rows(uint8_t *to, const uint8_t *a, const uint8_t *b, int f, int n) {
	int x = 0, g = 256 - f;
	if (!f) { memcpy(to, a, n); return; }
#ifdef __ARM_NEON__
	uint8x8_t vf = vdup_n_u8(f), vg = vdup_n_u8(g > 255 ? 255 : g);
	for (; x + 16 <= n; x += 16) {
		uint8x16_t p = vld1q_u8(a + x), q = vld1q_u8(b + x);
		uint16x8_t l = vmlal_u8(vmull_u8(vget_low_u8(p), vg), vget_low_u8(q), vf), h = vmlal_u8(vmull_u8(vget_high_u8(p), vg), vget_high_u8(q), vf);
		vst1q_u8(to + x, vcombine_u8(vrshrn_n_u16(l, 8), vrshrn_n_u16(h, 8)));
	}
#endif
	for (; x < n; x++) to[x] = (uint8_t)((a[x] * g + b[x] * f + 128) >> 8);
}

static uint8_t clip(int v) { return v < 0 ? 0 : v > 255 ? 255 : (uint8_t)v; }

static const short COEFF[2][4] = { { 102, 25, 52, 129 }, { 115, 14, 34, 135 } };       /* 601, 709: Vr Ug Vg Ub, 1/64 */

/* N pixels, N a multiple of 4; U and V have one value for two pixels */
static void colour(uint8_t *to, const uint8_t *y, const uint8_t *u, const uint8_t *v, int n, const short *k) {
	int x = 0;
#ifdef __ARM_NEON__
	int16x8_t c128 = vdupq_n_s16(128);
	uint8x8_t c16 = vdup_n_u8(16), c75 = vdup_n_u8(75);
	uint8x8x4_t px;
	px.val[3] = vdup_n_u8(255);
	for (; x + 8 <= n; x += 8, y += 8, u += 4, v += 4, to += 32) {
		uint32_t uw, vw;
		memcpy(&uw, u, 4); memcpy(&vw, v, 4);
		uint8x8_t ub = vreinterpret_u8_u32(vdup_n_u32(uw)), vb = vreinterpret_u8_u32(vdup_n_u32(vw));
		int16x8_t us = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(vzip_u8(ub, ub).val[0])), c128);
		int16x8_t vs = vsubq_s16(vreinterpretq_s16_u16(vmovl_u8(vzip_u8(vb, vb).val[0])), c128);
		int16x8_t l = vreinterpretq_s16_u16(vmull_u8(vqsub_u8(vld1_u8(y), c16), c75));
		px.val[0] = vqrshrun_n_s16(vqaddq_s16(l, vmulq_n_s16(us, k[3])), 6);
		px.val[1] = vqrshrun_n_s16(vqsubq_s16(vqsubq_s16(l, vmulq_n_s16(us, k[1])), vmulq_n_s16(vs, k[2])), 6);
		px.val[2] = vqrshrun_n_s16(vqaddq_s16(l, vmulq_n_s16(vs, k[0])), 6);
		vst4_u8(to, px);
	}
#endif
	for (; x < n; x++, y++, to += 4) {
		int l = (*y < 16 ? 0 : *y - 16) * 75 + 32, uu = u[0] - 128, vv = v[0] - 128;
		to[0] = clip((l + uu * k[3]) >> 6);
		to[1] = clip((l - uu * k[1] - vv * k[2]) >> 6);
		to[2] = clip((l + vv * k[0]) >> 6);
		to[3] = 255;
		if (x & 1) { u++; v++; }
	}
}

/* LINES lines of N pixels -> N rows; line 0 goes to the right */
static void turn(uint8_t *to, int row, const uint32_t *from, int n, int lines) {
	int x = 0;
#ifdef __ARM_NEON__
	if (lines == 8) for (; x + 4 <= n; x += 4) {
		for (int half = 0; half < 2; half++) {      /* half 0: lines 7..4, on the left */
			const uint32_t *l = from + x + (half ? 0 : 4 * n);
			uint32x4x2_t p = vtrnq_u32(vld1q_u32(l + 3 * n), vld1q_u32(l + 2 * n)), q = vtrnq_u32(vld1q_u32(l + n), vld1q_u32(l));
			uint32_t *d = (uint32_t *)(void *)(to + x * row) + 4 * half;
			int r = row / 4;
			vst1q_u32(d, vcombine_u32(vget_low_u32(p.val[0]), vget_low_u32(q.val[0])));
			vst1q_u32(d + r, vcombine_u32(vget_low_u32(p.val[1]), vget_low_u32(q.val[1])));
			vst1q_u32(d + 2 * r, vcombine_u32(vget_high_u32(p.val[0]), vget_high_u32(q.val[0])));
			vst1q_u32(d + 3 * r, vcombine_u32(vget_high_u32(p.val[1]), vget_high_u32(q.val[1])));
		}
	}
#endif
	for (; x < n; x++) {
		uint32_t *d = (uint32_t *)(void *)(to + x * row);
		for (int k = 0; k < lines; k++) d[lines - 1 - k] = from[k * n + x];
	}
}

static int draw(tube *t, const AVFrame *f, tube_shape s, uint8_t *to) {
	const int along = s.turned ? s.h : s.w, across = s.turned ? s.w : s.h, row = s.w * 4, pair = f->format == AV_PIX_FMT_NV21 ? 2 : 1;      /* NV21: V U V U ... in data[1] */
	const short *k = COEFF[f->colorspace == AVCOL_SPC_BT709 || (f->colorspace == AVCOL_SPC_UNSPECIFIED && f->height >= 720)];
	if (f->width < 2 || f->height < 2 || !tables(t, f->width, f->height, along)) return 0;
	uint8_t *mix = t->work, *ly = mix + f->width + 64, *lu = ly + along + 16, *lv = lu + along + 16;
	uint32_t *strip = (uint32_t *)(void *)(((uintptr_t)(lv + along + 16) + 31) & ~(uintptr_t)31);
	for (int y = 0, k0 = 0; y < across; y++) {
		int at = (int)((((2 * (int64_t)(s.turned < 0 ? across - 1 - y : y) + 1) * f->height * 128) / across) - 128);
		if (at < 0) at = 0;
		int i = at >> 8, w = at & 255;
		if (i >= f->height - 1) { i = f->height - 2; w = 255; }
		const uint8_t *a = f->data[0] + i * f->linesize[0];
		int c = (at + 128) >> 9;
		if (c >= (f->height + 1) / 2) c = (f->height + 1) / 2 - 1;
		const uint8_t *u = f->data[1] + c * f->linesize[1], *v = pair == 2 ? u++ : f->data[2] + c * f->linesize[2];
		mix_rows(mix, a, a + f->linesize[0], w, f->width);
		const short *xi = t->xi;
		const uint8_t *xf = t->xf;
		if (along == f->width) memcpy(ly, mix, along);
		else for (int x = 0; x < along; x++) { int p = mix[xi[x]], q = mix[xi[x] + 1]; ly[x] = (uint8_t)(p + (((q - p) * xf[x] + 128) >> 8)); }
		for (int x = 0; x < along; x += 2) { int g = (xi[x] + (xf[x] >> 7)) >> 1; lu[x >> 1] = u[g * pair]; lv[x >> 1] = v[g * pair]; }
		if (!s.turned) { colour(to + y * row, ly, lu, lv, along, k); continue; }
		colour((uint8_t *)(strip + k0 * along), ly, lu, lv, along, k);
		if (++k0 == LINES || y == across - 1) {     /* lines y-k0+1 .. y go to the columns from the right */
			uint8_t *d = to + (across - 1 - y) * 4;
			if (s.turned > 0) turn(d, row, strip, along, k0);
			else turn(d + (along - 1) * row, -row, strip, along, k0);           /* the other way round: from the last line and from below */
			k0 = 0;
		}
	}
	return 1;
}

/* ---- the picture thread ---- */
static int follow(tube *t, input *in, int *mine) {  /* 1 = a seek was done */
	pthread_mutex_lock(&t->lock);
	int want = t->serial;
	double to = t->target;
	pthread_mutex_unlock(&t->lock);
	if (want == *mine) return 0;
	int64_t ts = (int64_t)((to + in->origin) / av_q2d(in->st->time_base));
	if (in->x) in->n = index_find(in->x, in->track, ts);
	else if (av_seek_frame(in->f, in->st->index, ts, AVSEEK_FLAG_BACKWARD) < 0) av_seek_frame(in->f, in->st->index, ts, AVSEEK_FLAG_ANY);
	avcodec_flush_buffers(in->dec);
	*mine = want;
	return 1;
}

static void set_level(tube *t, AVCodecContext *d, int level) {
	t->s.level = level;
	d->skip_loop_filter = level >= 2 ? AVDISCARD_ALL : level == 1 ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
	d->skip_frame = level >= 4 ? AVDISCARD_NONKEY : level == 3 ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
}

static int free_slot(tube *t) {                     /* locked */
	for (int i = 0; i < SLOTS; i++) if (!t->state[i]) return i;
	return -1;
}

/* The server puts every film into 352x288 or 176x144 with black bars. They are cut off for 16:9 until a picture shows that they are part of the film. */
static void without_bars(tube *t, AVFrame *f) {
	const int b = t->bars, h = f->height;
	if (!b || h <= 2 * b) return;
	for (int y = 2; y < b - 4; y += 6) for (int side = 0; side < 2; side++) {
		const uint8_t *p = f->data[0] + (side ? h - 1 - y : y) * f->linesize[0];
		int light = 0;
		for (int x = 0; x < f->width; x += 4) light += p[x] > 50;
		if (light > 3) { pthread_mutex_lock(&t->lock); t->bars = 0; reshape(t); pthread_mutex_unlock(&t->lock); return; }
	}
	f->data[0] += b * f->linesize[0];
	for (int c = 1; c < 3; c++) f->data[c] += b / 2 * f->linesize[c];
	f->height = h - 2 * b;
}

static void picture(tube *t, AVFrame *f, int mine) {
	int64_t pts = f->best_effort_timestamp;
	double at = pts == AV_NOPTS_VALUE ? t->last_drawn + 0.04 : pts * av_q2d(t->v.st->time_base) - t->v.origin;
	pthread_mutex_lock(&t->lock);
	t->s.decoded++;
	if (mine != t->serial || at < t->target - 0.02 || at < t->dsp_from) { pthread_mutex_unlock(&t->lock); return; }        /* on the way from the key picture */
	double behind = t->any ? t->now - at : 0;       /* before the first one is shown nothing can be late */
	t->s.behind = behind;
	int level = t->s.level;
	if (behind > 3) level = 4;
	else if (behind > 0.6) level = level > 3 ? level : 3;
	else if (behind > 0.25) level = level > 2 ? level : 2;
	else if (behind > 0.08) level = level > 1 ? level : 1;
	else if (behind < 0 && level == 4) level = 2;
	else if (t->s.queue >= SLOTS / 2 && level) level--;                         /* ahead again: a step back towards the full picture */
	if (level != t->s.level && !t->dsp) set_level(t, t->v.dec, level);
	if (behind > 0.12 && at - t->last_drawn < 0.25 && at > t->last_drawn) { t->s.late++; pthread_mutex_unlock(&t->lock); return; }
	int slot;
	while ((slot = free_slot(t)) < 0 && !t->quit && mine == t->serial) pthread_cond_wait(&t->wake, &t->lock);
	if (t->quit || mine != t->serial) { pthread_mutex_unlock(&t->lock); return; }
	t->state[slot] = 3;
	if (!t->mem[slot]) t->mem[slot] = av_malloc(TUBE_CANVAS_W * TUBE_CANVAS_H * 4);
	pthread_mutex_unlock(&t->lock);
	double b = spent();
	int good = t->mem[slot] && f->format == AV_PIX_FMT_YUV420P + 0;
	if (!good && t->mem[slot] && (f->format == AV_PIX_FMT_YUVJ420P || f->format == AV_PIX_FMT_NV21)) good = 1;
	AVFrame view = *f;                              /* only to look through: f keeps the picture */
	if (good) without_bars(t, &view);
	pthread_mutex_lock(&t->lock);
	const tube_shape shape = t->as[slot] = t->shape;
	pthread_mutex_unlock(&t->lock);
	if (good) good = draw(t, &view, shape, t->mem[slot]);
	b = spent() - b;
	pthread_mutex_lock(&t->lock);
	if (!good) t->s.picture_error = 1;
	t->draw_sum += b; t->drawn++;
	if (good && mine == t->serial) { t->state[slot] = 1; t->when[slot] = at; t->last_drawn = at; t->s.queue++; }
	else t->state[slot] = 0;
	pthread_mutex_unlock(&t->lock);
}

/* ---- the DSP in front of FFmpeg ----
 * Only the picture thread uses it. Any trouble: this film goes on with FFmpeg from the last key picture; the next film asks the DSP again. */
static int dsp_open(tube *t) {
	const AVCodecParameters *c = t->v.st->codecpar;
	int why = HD2_NO;
	if (c->codec_id != AV_CODEC_ID_H264 || t->dsp) return 0;
	t->dsp = hd2vdec_open(c->extradata, c->extradata_size, &why);
	if (t->dsp) t->dsp_later = 0;
	else if (why != HD2_LATER) t->dsp_later = 0;
	pthread_mutex_lock(&t->lock);
	t->s.dsp = t->dsp ? 1 : t->s.dsp;
	if (t->dsp) t->s.level = 0;
	pthread_mutex_unlock(&t->lock);
	return t->dsp != NULL;
}
static void dsp_leave(tube *t, int mine) {
	double from = t->last_drawn;
	pthread_mutex_lock(&t->lock);
	t->s.dsp = -1;
	t->s.dsp_error = hd2vdec_error(t->dsp);
	t->dsp_from = mine == t->serial && from > t->target ? from + 0.001 : 0;
	if (from < t->target) from = t->target;
	pthread_mutex_unlock(&t->lock);
	hd2vdec_close(t->dsp);
	t->dsp = NULL;
	int64_t ts = (int64_t)((from + t->v.origin) / av_q2d(t->v.st->time_base));
	if (t->v.x) t->v.n = index_find(t->v.x, t->v.track, ts);
	else if (av_seek_frame(t->v.f, t->v.st->index, ts, AVSEEK_FLAG_BACKWARD) < 0) av_seek_frame(t->v.f, t->v.st->index, ts, AVSEEK_FLAG_ANY);
	avcodec_flush_buffers(t->v.dec);
}
/* Takes what is ready. MS: how long to wait for the first. 1 = the end came, -1 = failed. */
static int dsp_take(tube *t, AVFrame *f, int mine, int ms, double *out) {
	hd2vdec_picture p;
	int k;
	while ((k = hd2vdec_next(t->dsp, ms, &p)) == HD2_PICTURE) {
		double d = spent();
		av_frame_unref(f);
		f->format = AV_PIX_FMT_NV21;
		f->width = p.width; f->height = p.height;
		f->data[0] = (uint8_t *)(uintptr_t)p.y; f->data[1] = (uint8_t *)(uintptr_t)p.vu;    /* only read */
		f->linesize[0] = f->linesize[1] = p.row;
		f->colorspace = p.matrix;                       /* as FFmpeg does it: the container often does not say it */
		f->best_effort_timestamp = av_rescale_q(p.at, (AVRational){ 1, 1000000 }, t->v.st->time_base);
		picture(t, f, mine);
		av_frame_unref(f);
		hd2vdec_give(t->dsp, p.index);
		*out += spent() - d;
		ms = 0;
	}
	return k == HD2_END ? 1 : k == HD2_FAILED ? -1 : 0;
}
/* One piece of the film, NULL = there is no more. 0 = failed. */
static int dsp_work(tube *t, const AVPacket *p, AVFrame *f, int mine, double *out) {
	const AVRational us = { 1, 1000000 };
	int stop = 0, r;
	if (!p) {
		if (hd2vdec_finish(t->dsp)) return 0;
		for (;;) {
			if ((r = dsp_take(t, f, mine, 50, out)) != 0) return r > 0;
			pthread_mutex_lock(&t->lock);
			stop = t->quit || mine != t->serial;
			pthread_mutex_unlock(&t->lock);
			if (stop) return 1;
		}
	}
	const int64_t at = p->pts != AV_NOPTS_VALUE ? p->pts : p->dts;
	while (!(r = hd2vdec_send(t->dsp, p->data, p->size, (p->flags & AV_PKT_FLAG_KEY) != 0, av_rescale_q(at, t->v.st->time_base, us)))) {
		if (dsp_take(t, f, mine, 20, out) < 0) return 0;
		pthread_mutex_lock(&t->lock);
		stop = t->quit || mine != t->serial;
		pthread_mutex_unlock(&t->lock);
		if (stop) return 1;
	}
	return r > 0 && dsp_take(t, f, mine, 0, out) >= 0;
}

static void *picture_thread(void *o) {
	tube *t = o;
	AVPacket *p = av_packet_alloc();
	AVFrame *f = av_frame_alloc();
	int mine = 0, end = 0, bad = 0, fresh = 0;             /* fresh: the DSP needs a key picture first */
	t->dsp_later = 5;
	if (p && f) fresh = dsp_open(t);
	while (p && f) {
		pthread_mutex_lock(&t->lock);
		while (!t->quit && end && mine == t->serial) pthread_cond_wait(&t->wake, &t->lock);
		int quit = t->quit;
		t->v_wait = 1;
		t->wait_since = wall();
		pthread_mutex_unlock(&t->lock);
		if (quit) break;
		if (follow(t, &t->v, &mine)) {
			end = bad = 0;
			pthread_mutex_lock(&t->lock); t->v_end = 0; t->dsp_from = 0; set_level(t, t->v.dec, 0); pthread_mutex_unlock(&t->lock);
			if (t->dsp) { if (hd2vdec_flush(t->dsp)) dsp_leave(t, mine); else fresh = 1; }
		}
		int e = next_packet(&t->v, p);
		pthread_mutex_lock(&t->lock);
		t->v_wait = 0;
		pthread_mutex_unlock(&t->lock);
		if (e >= 0 && p->stream_index != t->v.st->index) { av_packet_unref(p); continue; }
		if (e < 0 && e != AVERROR_EOF && ++bad < 3) continue;
		if (e < 0 && e != AVERROR_EOF) t->s.picture_error = 2;
		double b = spent(), out = 0;
		if (!t->dsp && t->dsp_later > 0 && e >= 0 && p->flags & AV_PKT_FLAG_KEY && t->any) {
			t->dsp_later--;
			if (dsp_open(t)) {                      /* the pictures FFmpeg still has belong before this one */
				fresh = 1;
				avcodec_send_packet(t->v.dec, NULL);
				while (!avcodec_receive_frame(t->v.dec, f)) { picture(t, f, mine); av_frame_unref(f); }
				avcodec_flush_buffers(t->v.dec);
			}
		}
		if (t->dsp) {
			int good = 1;
			if (e >= 0 && fresh && !(p->flags & AV_PKT_FLAG_KEY)) { av_packet_unref(p); continue; }
			fresh = 0;
			good = dsp_work(t, e < 0 ? NULL : p, f, mine, &out);
			if (e >= 0) av_packet_unref(p);
			pthread_mutex_lock(&t->lock);
			t->decode_sum += spent() - b - out; t->timed++;
			if (good && e < 0 && mine == t->serial) { end = 1; t->v_end = 1; }
			pthread_mutex_unlock(&t->lock);
			if (!good) dsp_leave(t, mine);
			continue;
		}
		int n = 0, r = avcodec_send_packet(t->v.dec, e < 0 ? NULL : p);
		if (e >= 0) av_packet_unref(p);
		if (r < 0 && r != AVERROR_EOF && ++bad > 200) { t->s.picture_error = 3; e = AVERROR_EOF; }
		while (!avcodec_receive_frame(t->v.dec, f)) {
			double d = spent();
			n++;
			picture(t, f, mine);
			av_frame_unref(f);
			out += spent() - d;
		}
		pthread_mutex_lock(&t->lock);
		t->decode_sum += spent() - b - out; t->timed++;
		if (!n) t->s.skipped += t->s.level >= 3;
		if (e < 0 && mine == t->serial) { end = 1; t->v_end = 1; }
		pthread_mutex_unlock(&t->lock);
	}
	hd2vdec_close(t->dsp);
	t->dsp = NULL;
	av_packet_free(&p);
	av_frame_free(&f);
	return NULL;
}

/* ---- the sound thread ---- */
static int16_t sample(const AVFrame *f, int c, int i) {
	const int planar = av_sample_fmt_is_planar(f->format), n = f->ch_layout.nb_channels;
	const uint8_t *d = f->extended_data[planar ? c : 0];
	const int at = planar ? i : i * n + c;
	float v;
	switch (av_get_packed_sample_fmt(f->format)) {
	case AV_SAMPLE_FMT_FLT: v = ((const float *)(const void *)d)[at] * 32768.f; return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	case AV_SAMPLE_FMT_S16: return ((const int16_t *)(const void *)d)[at];
	case AV_SAMPLE_FMT_S32: return (int16_t)(((const int32_t *)(const void *)d)[at] >> 16);
	default: return 0;
	}
}

static void stereo(const AVFrame *f, int from, int n, int16_t *to) {
	const int c = f->ch_layout.nb_channels;
	int i = 0;
	if (f->format == AV_SAMPLE_FMT_FLTP && c <= 2) {                             /* AAC, MP3 */
		const float *l = (const float *)(const void *)f->extended_data[0] + from, *r = c == 2 ? (const float *)(const void *)f->extended_data[1] + from : l;
#ifdef __ARM_NEON__
		for (; i + 4 <= n; i += 4) {                 /* the conversion to 1/32768 saturates */
			int16x4x2_t s;
			s.val[0] = vqrshrn_n_s32(vcvtq_n_s32_f32(vld1q_f32(l + i), 31), 16);
			s.val[1] = vqrshrn_n_s32(vcvtq_n_s32_f32(vld1q_f32(r + i), 31), 16);
			vst2_s16(to + 2 * i, s);
		}
#endif
		for (; i < n; i++) {
			float a = l[i] * 32768.f, b = r[i] * 32768.f;
			to[2 * i] = (int16_t)(a > 32767 ? 32767 : a < -32768 ? -32768 : a);
			to[2 * i + 1] = (int16_t)(b > 32767 ? 32767 : b < -32768 ? -32768 : b);
		}
		return;
	}
	for (; i < n; i++) {
		int l = sample(f, 0, from + i), r = c > 1 ? sample(f, 1, from + i) : l;
		if (c >= 5) {                                /* L R C (LFE) Ls Rs */
			int m = sample(f, 2, from + i), k = c == 5 ? 3 : 4;
			l = (l * 2 + m * 1.4f + sample(f, k, from + i) * 1.4f) / 3.4f;
			r = (r * 2 + m * 1.4f + sample(f, k + 1, from + i) * 1.4f) / 3.4f;
		}
		to[2 * i] = (int16_t)l;
		to[2 * i + 1] = (int16_t)r;
	}
}

static void *sound_thread(void *o) {
	tube *t = o;
	AVPacket *p = av_packet_alloc();
	AVFrame *f = av_frame_alloc();
	int mine = 0, end = 0, bad = 0;
	while (p && f) {
		pthread_mutex_lock(&t->lock);
		while (!t->quit && mine == t->serial && (end || t->count > t->cap - t->rate / 4)) pthread_cond_wait(&t->wake, &t->lock);
		int quit = t->quit;
		pthread_mutex_unlock(&t->lock);
		if (quit) break;
		if (follow(t, &t->a, &mine)) { end = bad = 0; pthread_mutex_lock(&t->lock); t->a_end = 0; pthread_mutex_unlock(&t->lock); }
		int e = next_packet(&t->a, p);
		if (e >= 0 && p->stream_index != t->a.st->index) { av_packet_unref(p); continue; }
		if (e < 0 && e != AVERROR_EOF && ++bad < 3) continue;
		if (e < 0 && e != AVERROR_EOF) t->s.sound_error = 2;
		avcodec_send_packet(t->a.dec, e < 0 ? NULL : p);
		if (e >= 0) av_packet_unref(p);
		while (!avcodec_receive_frame(t->a.dec, f)) {
			int64_t pts = f->best_effort_timestamp;
			int from = 0, n = f->nb_samples;
			pthread_mutex_lock(&t->lock);
			double at = pts != AV_NOPTS_VALUE ? pts * av_q2d(t->a.st->time_base) - t->a.origin : t->head_at + (double)t->count / t->rate;
			if (mine == t->serial && at < t->target) {      /* before the place that was asked for */
				from = (int)((t->target - at) * t->rate);
				if (from > n) from = n;
				at += (double)from / t->rate;
				n -= from;
			}
			if (f->sample_rate != t->rate) { t->s.sound_error = 4; n = 0; }
			if (n > t->cap) n = t->cap;
			while (!t->quit && mine == t->serial && t->count + n > t->cap) pthread_cond_wait(&t->wake, &t->lock);
			if (!t->quit && mine == t->serial && n) {
				if (!t->count) t->head_at = at;
				int w = (t->head + t->count) % t->cap, first = n < t->cap - w ? n : t->cap - w;
				stereo(f, from, first, t->pcm + 2 * w);
				if (n > first) stereo(f, from + first, n - first, t->pcm);
				t->count += n;
			}
			pthread_mutex_unlock(&t->lock);
			av_frame_unref(f);
		}
		pthread_mutex_lock(&t->lock);
		if (e < 0 && mine == t->serial) { end = 1; t->a_end = 1; }
		pthread_mutex_unlock(&t->lock);
	}
	av_packet_free(&p);
	av_frame_free(&f);
	return NULL;
}

/* ---- the time line of the sound ---- */
static void add_mark(tube *t, int64_t from, double at, int moving) {
	if (t->nmarks) {
		mark *m = &t->marks[t->nmarks - 1];
		double there = m->at + (m->moving ? (double)(from - m->from) / t->rate : 0);
		if (m->moving == moving && fabs(there - at) < 0.002) return;                /* the line just goes on */
		if (m->from == from) { m->at = at; m->moving = moving; return; }
	}
	if (t->nmarks == MARKS) memmove(t->marks, t->marks + 1, --t->nmarks * sizeof(mark));
	t->marks[t->nmarks++] = (mark){ from, at, moving };
}

static int enough(tube *t) { return !t->v.src.enough || t->v.src.enough(t->v.src.ctx); }

static int starving(tube *t) {                      /* locked: the picture has nothing and waits for bytes */
	int was = t->hold;
	if (t->v_end || (t->s.queue >= READY && (!t->hold || enough(t)))) t->hold = 0;
	else if (!t->any) t->hold = 1;
	else if (!t->s.queue && t->v_wait && wall() - t->wait_since > 0.3) t->hold = 1;
	t->s.stops += t->hold && !was;
	return t->s.holding = t->hold;
}

void tube_sound(tube *t, int16_t *pcm, int frames) {
	pthread_mutex_lock(&t->lock);
	int hold = starving(t), got = 0;
	double end = t->head_at;
	if (!hold && t->a_on) {
		int n = got = frames < t->count ? frames : t->count;
		if (n) add_mark(t, t->filled, t->head_at, 1);
		for (int16_t *to = pcm; n;) {
			int k = n < t->cap - t->head ? n : t->cap - t->head;
			memcpy(to, t->pcm + 2 * t->head, 4 * k);
			to += 2 * k; n -= k;
			t->head = (t->head + k) % t->cap;
		}
		t->count -= got;
		t->head_at += (double)got / t->rate;
		end = t->head_at;
		if (got < frames && !t->a_end) {
			t->s.holding = 1;
			if (!enough(t)) { t->hold = 1; t->s.stops++; }                      /* once, and long enough, not many short ones */
		}
	}
	if (got < frames) {
		memset(pcm + 2 * got, 0, 4 * (frames - got));
		if (!hold && t->a_end && !t->over) { t->over = 1; t->over_at = end; }
		int go = !hold && (!t->a_on || t->a_end);   /* no (more) sound: time goes on for the picture */
		add_mark(t, t->filled + got, end, go);
		if (go) t->head_at = end + (double)(frames - got) / t->rate;
	}
	t->filled += frames;
	pthread_cond_broadcast(&t->wake);
	pthread_mutex_unlock(&t->lock);
}

double tube_clock(tube *t, int64_t played) {
	pthread_mutex_lock(&t->lock);
	double r = t->target;
	if (played > t->filled) played = t->filled;
	for (int i = t->nmarks - 1; i >= 0; i--) {
		const mark *m = &t->marks[i];
		if (played < m->from && i) continue;
		r = m->at + (m->moving && played > m->from ? (double)(played - m->from) / t->rate : 0);
		break;
	}
	t->now = r;
	pthread_mutex_unlock(&t->lock);
	return r;
}

/* ---- from outside ---- */
int tube_take(tube *t, double now, tube_picture *p) {
	int best = -1, first = -1;
	pthread_mutex_lock(&t->lock);
	for (int i = 0; i < SLOTS; i++) if (t->state[i] == 1) {
		if (first < 0 || t->when[i] < t->when[first]) first = i;
		if (t->when[i] <= now + 0.008 && (best < 0 || t->when[i] > t->when[best])) best = i;
	}
	if (best < 0 && !t->any) best = first;           /* something to look at while the rest comes */
	if (best >= 0) {
		for (int i = 0; i < SLOTS; i++) if (t->state[i] == 1 && t->when[i] < t->when[best]) { t->state[i] = 0; t->s.queue--; t->s.late++; }
		t->state[best] = 2;
		t->s.queue--;
		t->any = 1;
		t->refs++;
		t->s.shown++;
		*p = (tube_picture){ t->mem[best], t->as[best].w, t->as[best].h, t->as[best].w * 4, t->as[best].turned, t->when[best], best };
		pthread_cond_broadcast(&t->wake);
	}
	pthread_mutex_unlock(&t->lock);
	return best >= 0;
}

static void unref(tube *t) {                        /* locked; unlocks */
	int last = --t->refs == 0;
	pthread_mutex_unlock(&t->lock);
	if (!last) return;
	for (int i = 0; i < SLOTS; i++) av_free(t->mem[i]);
	free(t->xi); free(t->xf); free(t->work); free(t->pcm);
	pthread_mutex_destroy(&t->lock);
	pthread_cond_destroy(&t->wake);
	free(t);
}

void tube_give(tube *t, int slot) {
	pthread_mutex_lock(&t->lock);
	t->state[slot] = 0;
	pthread_cond_broadcast(&t->wake);
	unref(t);
}

void tube_turn(tube *t, int side) {
	pthread_mutex_lock(&t->lock);
	t->side = side;
	reshape(t);
	pthread_mutex_unlock(&t->lock);
}

void tube_seek(tube *t, double to) {
	pthread_mutex_lock(&t->lock);
	double len = tube_length(t);
	if (len > 1 && to > len - 1) to = len - 1;
	if (to < 0) to = 0;
	t->target = t->now = t->head_at = to;
	t->serial++;
	for (int i = 0; i < SLOTS; i++) if (t->state[i] == 1) t->state[i] = 0;
	t->s.queue = 0;
	t->any = 0;
	t->hold = 1;
	t->last_drawn = to;
	t->head = t->count = 0;
	t->filled = 0;
	t->nmarks = 0;
	t->v_end = t->a_end = t->over = 0;
	pthread_cond_broadcast(&t->wake);
	pthread_mutex_unlock(&t->lock);
}

double tube_length(tube *t) {
	int64_t d = t->v.f->duration, s = t->v.st->duration;
	return d > 0 ? d / (double)AV_TIME_BASE : s > 0 ? s * av_q2d(t->v.st->time_base) : 0;
}

int tube_rate(tube *t) { return t->rate; }
int tube_has_amr(void) { return avcodec_find_decoder(AV_CODEC_ID_AMR_NB) != NULL; }

int tube_ready(tube *t) {
	pthread_mutex_lock(&t->lock);
	int r = (t->v_end || (t->s.queue >= READY && enough(t))) && (!t->a_on || t->a_end || t->count > t->rate / 2);
	pthread_mutex_unlock(&t->lock);
	return r;
}

int tube_ended(tube *t) {
	pthread_mutex_lock(&t->lock);
	int r = t->v_end && !t->s.queue && t->now >= t->last_drawn && (!t->a_on || (t->over && t->now >= t->over_at));
	pthread_mutex_unlock(&t->lock);
	return r;
}

void tube_look(tube *t, tube_stats *s) {
	pthread_mutex_lock(&t->lock);
	*s = t->s;
	s->decode_ms = t->timed ? 1000 * t->decode_sum / t->timed : 0;
	s->draw_ms = t->drawn ? 1000 * t->draw_sum / t->drawn : 0;
	s->part = t->x != NULL;
	s->odd = t->v.odd | t->a.odd;
	pthread_mutex_unlock(&t->lock);
}

static int start(pthread_t *th, void *(*f)(void *), tube *t) {
	pthread_attr_t a;
	pthread_attr_init(&a);
	pthread_attr_setstacksize(&a, 512 * 1024);       /* the default of 512 KB on iOS is said aloud: H.264 needs some */
	int r = pthread_create(th, &a, f, t);
	pthread_attr_destroy(&a);
	return !r;
}

tube *tube_open(tube_source pic, tube_source snd, double from, int side, const char **why) {
	tube *t = calloc(1, sizeof *t);
	const char *bad = "no memory", *quiet = NULL;
	if (why) *why = NULL;
	if (t) {
		pthread_mutex_init(&t->lock, NULL);
		pthread_cond_init(&t->wake, NULL);
		t->refs = 1;
		t->side = side;
		t->v.src = pic;
		t->a.src = snd;
		if (!tube_whole && pic.part && snd.part) t->x = index_open(pic.part, pic.ctx, snd.ctx, pic.size);
		for (;;) {                                   /* with the small head, and if that does not do, as a whole */
			t->v.x = t->a.x = t->x;
			bad = open_input(&t->v, AVMEDIA_TYPE_VIDEO);
			quiet = bad || !snd.read ? NULL : open_input(&t->a, AVMEDIA_TYPE_AUDIO);
			if (!t->x || (!bad && !quiet)) break;
			clear(&t->v); clear(&t->a);
			index_close(t->x);
			t->x = NULL;
		}
	}
	tube_whole = 0;
	if (!bad) {
		AVCodecParameters *c = t->v.st->codecpar;
		AVRational r = c->sample_aspect_ratio;
		if (c->codec_id == AV_CODEC_ID_H263 && c->height == c->width * 9 / 11) t->bars = c->height == 288 ? 44 : 22;
		t->pa = !t->bars && r.num > 0 && r.den > 0 ? av_q2d(r) : 1;
		t->s.source_w = c->width; t->s.source_h = c->height;
		reshape(t);
		t->s.turned = t->shape.turned;
		t->rate = 44100;
		if (snd.read) {
			if (quiet) t->s.sound_error = 1;            /* a film without (usable) sound still plays */
			else { t->a_on = 1; t->rate = t->a.dec->sample_rate; }
		}
		if (t->rate < 8000 || t->rate > 48000) { t->a_on = 0; t->s.sound_error = 4; t->rate = 44100; }
		t->cap = t->rate * 3 / 2;
		t->pcm = malloc(4 * t->cap);
		t->hold = 1;
		if (from > 0) tube_seek(t, from);
		if (!t->pcm) bad = "no memory";
		else {
			t->v_on = start(&t->vt, picture_thread, t);
			if (!t->v_on) bad = "no thread";
			else if (t->a_on && !start(&t->at, sound_thread, t)) { t->a_on = 0; t->s.sound_error = 5; }
		}
	}
	if (!bad) return t;
	if (why) *why = bad;
	if (t) tube_close(t);
	else { if (pic.release) pic.release(pic.ctx); if (snd.release) snd.release(snd.ctx); }
	return NULL;
}

void tube_close(tube *t) {
	pthread_mutex_lock(&t->lock);
	t->quit = 1;
	pthread_cond_broadcast(&t->wake);
	pthread_mutex_unlock(&t->lock);
	if (t->v.src.stop) t->v.src.stop(t->v.src.ctx);
	if (t->a.src.stop) t->a.src.stop(t->a.src.ctx);
	if (t->v_on) pthread_join(t->vt, NULL);
	if (t->a_on) pthread_join(t->at, NULL);
	shut(&t->v);
	shut(&t->a);
	index_close(t->x);
	pthread_mutex_lock(&t->lock);
	unref(t);
}

int tube_still(tube_source src, int w, int h, uint8_t *px, tube_info *info) {
	int good = 0;
	tube *t = calloc(1, sizeof *t);
	memset(info, 0, sizeof *info);
	if (!t) { if (src.release) src.release(src.ctx); return 0; }
	t->v.src = src;
	AVPacket *p = av_packet_alloc();
	AVFrame *f = av_frame_alloc();
	if (p && f && !open_input(&t->v, AVMEDIA_TYPE_VIDEO)) {
		const AVCodecParameters *c = t->v.st->codecpar;
		AVRational r = c->sample_aspect_ratio;
		double a = (double)c->width / c->height * (r.num > 0 && r.den > 0 ? av_q2d(r) : 1);
		info->source_w = c->width; info->source_h = c->height;
		info->length = tube_length(t);
		t->shape.w = a * h > w ? w : (int)(a * h) & ~3;
		t->shape.h = a * h > w ? (int)(w / a) & ~1 : h;
		if (t->shape.w < 8) t->shape.w = 8;
		if (t->shape.h < 8) t->shape.h = 8;
		info->w = t->shape.w; info->h = t->shape.h;
		double at = info->length > 0 ? fmin(info->length * 0.1, 60) : 0;            /* the first picture of a film is often black */
		int64_t ts = (int64_t)((at + t->v.origin) / av_q2d(t->v.st->time_base));   /* the next key picture; the one before may be the black first one */
		if (av_seek_frame(t->v.f, t->v.st->index, ts, 0) < 0) av_seek_frame(t->v.f, t->v.st->index, ts, AVSEEK_FLAG_BACKWARD);
		t->v.dec->skip_loop_filter = AVDISCARD_ALL;
		for (int n = 0, e = 0; n < 400 && e >= 0 && !good;) {
			e = av_read_frame(t->v.f, p);
			if (e >= 0 && p->stream_index != t->v.st->index) { av_packet_unref(p); continue; }
			n++;
			avcodec_send_packet(t->v.dec, e < 0 ? NULL : p);
			if (e >= 0) av_packet_unref(p);
			while (!good && !avcodec_receive_frame(t->v.dec, f)) {
				if (f->format == AV_PIX_FMT_YUV420P || f->format == AV_PIX_FMT_YUVJ420P) good = draw(t, f, t->shape, px);
				else e = -1;
				av_frame_unref(f);
			}
		}
	}
	av_packet_free(&p);
	av_frame_free(&f);
	shut(&t->v);
	free(t->xi); free(t->xf); free(t->work);
	free(t);
	return good;
}
