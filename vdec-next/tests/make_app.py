"""make_app.py VDEC-NEXT W   app/tube.c and tube.h out of the YouTube app's own; stops if a place is not there once. hd2vdec.c is not made here."""
import sys
N = sys.argv[1]
# ---- the player: tube.c of the YouTube app with the DSP in front; places are found by their text
W = sys.argv[2]
t = open(W + r'\youtube\app\tube.c', encoding='utf-8', newline='').read()
crlf = '\r\n' in t
t = t.replace('\r\n', '\n')
EDITS = [
('#include "tube.h"\n', '#include "tube.h"\n#include "hd2vdec.h"\n'),
# state
("	short *xi;\n	uint8_t *xf, *work;\n", """	short *xi;
	uint8_t *xf, *work;
	hd2vdec *dsp;                                   /* the picture thread's: the film is decoded by the DSP; NULL = by FFmpeg */
	int dsp_later;                                  /* key pictures at which to ask again: the sound has not run yet in this start */
	double dsp_from;                                /* after a change of the decoder: up to here it was shown already */
"""),
# drawing: V and U in turns
("		const uint8_t *u = f->data[1] + c * f->linesize[1], *v = f->data[2] + c * f->linesize[2];\n",
 "		const uint8_t *u = f->data[1] + c * f->linesize[1], *v = pair == 2 ? u++ : f->data[2] + c * f->linesize[2];\n"),
("lu[x >> 1] = u[g]; lv[x >> 1] = v[g]; }\n", "lu[x >> 1] = u[g * pair]; lv[x >> 1] = v[g * pair]; }\n"),
("	const int along = s.turned ? s.h : s.w, across = s.turned ? s.w : s.h, row = s.w * 4;\n",
 "	const int along = s.turned ? s.h : s.w, across = s.turned ? s.w : s.h, row = s.w * 4, pair = f->format == AV_PIX_FMT_NV21 ? 2 : 1;      /* NV21: V U V U ... in data[1] */\n"),
("	if (!good && t->mem[slot] && f->format == AV_PIX_FMT_YUVJ420P) good = 1;\n",
 "	if (!good && t->mem[slot] && (f->format == AV_PIX_FMT_YUVJ420P || f->format == AV_PIX_FMT_NV21)) good = 1;\n"),
# not shown twice after a change
("	if (mine != t->serial || at < t->target - 0.02) { pthread_mutex_unlock(&t->lock); return; }",
 "	if (mine != t->serial || at < t->target - 0.02 || at < t->dsp_from) { pthread_mutex_unlock(&t->lock); return; }"),
# the levels leave work out of FFmpeg; the DSP does all of it
("	if (level != t->s.level) set_level(t, t->v.dec, level);\n", "	if (level != t->s.level && !t->dsp) set_level(t, t->v.dec, level);\n"),
("static void *picture_thread(void *o) {\n", r"""/* ---- the DSP in front of FFmpeg ----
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
"""),
("	int mine = 0, end = 0, bad = 0;\n	while (p && f) {\n		pthread_mutex_lock(&t->lock);\n		while (!t->quit && end && mine == t->serial)",
 "	int mine = 0, end = 0, bad = 0, fresh = 0;             /* fresh: the DSP needs a key picture first */\n	t->dsp_later = 5;\n	if (p && f) fresh = dsp_open(t);\n	while (p && f) {\n		pthread_mutex_lock(&t->lock);\n		while (!t->quit && end && mine == t->serial)"),
("		if (follow(t, &t->v, &mine)) { end = bad = 0; pthread_mutex_lock(&t->lock); t->v_end = 0; set_level(t, t->v.dec, 0); pthread_mutex_unlock(&t->lock); }\n",
 "		if (follow(t, &t->v, &mine)) {\n			end = bad = 0;\n			pthread_mutex_lock(&t->lock); t->v_end = 0; t->dsp_from = 0; set_level(t, t->v.dec, 0); pthread_mutex_unlock(&t->lock);\n			if (t->dsp) { if (hd2vdec_flush(t->dsp)) dsp_leave(t, mine); else fresh = 1; }\n		}\n"),
("		double b = spent(), out = 0;\n		int n = 0, r = avcodec_send_packet(t->v.dec, e < 0 ? NULL : p);\n", """		double b = spent(), out = 0;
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
"""),
("	av_packet_free(&p);\n	av_frame_free(&f);\n	return NULL;\n}\n\n/* ---- the sound thread ---- */\n",
 "	hd2vdec_close(t->dsp);\n	t->dsp = NULL;\n	av_packet_free(&p);\n	av_frame_free(&f);\n	return NULL;\n}\n\n/* ---- the sound thread ---- */\n"),
]
HEAD = [('	int sound_error, picture_error;\n', '	int sound_error, picture_error;\n	int dsp, dsp_error;                             /* 1 the DSP decodes, 0 FFmpeg from the start, -1 FFmpeg after the DSP failed: dsp_error says why */\n')]
def make(t, edits):
    for a, b in edits:
        assert t.count(a) == 1, (t.count(a), a)
        t = t.replace(a, b)
    return t
t = make(t, EDITS)
h = make(open(W + r'\youtube\app\tube.h', encoding='utf-8', newline='').read().replace('\r\n', '\n'), HEAD)
open(N + r'\app\tube.c', 'w', encoding='utf-8', newline='\n').write(t)
open(N + r'\app\tube.h', 'w', encoding='utf-8', newline='\n').write(h)
print('tube.c crlf:', crlf, len(t))
