/* PC test of the whole chain: tube.c -> hd2vdec.c -> (what IOS6LeoVdec.h does) -> leo_vdec_session.h -> shared memory rings -> a made-up DSP
 * that decodes with FFmpeg and watches every rule: addresses only inside the pool, buffers only when they are its own, nothing after DETACH.
 * It proves our side against OUR reading of the messages. What the real DSP does only the phone can say.
 * chain_test FILM.mp4 [FILM2.mp4 ...] */
#include "../app/tube.c"
#include "../kernel/leo_vdec_session.h"
#include "../kernel/hd2vdec_abi.h"
#include "../kernel/IOS6LeoVdecClip.inc"
#include <stdio.h>
#include <unistd.h>
#define CHECK(x) do{if(!(x)){printf("FAILED line %d (%s): %s\n",__LINE__,name,#x);exit(1);}}while(0)
static const char *name = "";

/* ---- shared memory, layout as on a real HD2: 40 byte head, 16 KB ring ---- */
static uint8_t m[0x100000] __attribute__((aligned(16)));
enum { ST = 0x5000, RX = ST + 20, TXD = 0x8000, RXD = 0xa000, SIZE = 8192, AUD = 0x7000 };
static uint32_t g(uint32_t a) { uint32_t v; memcpy(&v, m + a, 4); return v; }
static void p4(uint32_t a, uint32_t v) { memcpy(m + a, &v, 4); }
enum { POOL_PA = 0x20000000, POOL = 16 << 20 };
static uint8_t *pool;
static int real_time, writes;
static uint64_t now;

/* ---- the made-up DSP ---- */
enum { OUTS = 32 };
static struct {
	/* faults */
	int silent_at, refuse_at, fatal_at, error_at, close_at, garbage_at, late_ms, fast, less_out, big;
	/* session */
	uint32_t from; int live, inited, w, h, outs, ins, sets, last[4], n, freed;
	uint32_t in_pa, in_bytes, out_pa[OUTS]; int out_mine[OUTS]; uint32_t out_bytes;
	AVCodecContext *dec; AVFrame *wait[256]; int nwait, eos;
	uint32_t in_wait[64]; int nin;
	int queued, given, flushes, closes, attaches, stuck;
} q;
static uint8_t out[1 << 16];
static struct { int at, end; uint64_t due; } msg[512];
static int nmsg, out_n;
static uint32_t far_tail;

static void say(uint32_t type, uint32_t to, const uint32_t *w, int n, int late) {
	uint32_t h[4] = { (uint32_t)(16 + n * 4) | 0x110000U, type << 24, 0xd5b0, to };
	if (out_n + 16 + n * 4 > (int)sizeof out) { CHECK(nmsg == 0); }
	CHECK(nmsg < 512);
	msg[nmsg].at = out_n;
	memcpy(out + out_n, h, 16); memcpy(out + out_n + 16, w, (size_t)n * 4);
	out_n += 16 + n * 4;
	msg[nmsg].end = out_n; msg[nmsg++].due = now + (uint64_t)late;
}
static void event(uint32_t id, const uint32_t *w, int n) {
	uint32_t e[60] = { id, 0, (uint32_t)n * 4 };
	memcpy(e + 3, w, (size_t)n * 4);
	say(0xc0, q.from, e, 3 + n, 0);
}
static void frame_event(uint32_t status, int i, int64_t ts) {
	uint32_t w[46] = { status };
	if (!status) {
		w[1] = q.out_pa[i]; w[2] = 0x700 + (uint32_t)i; w[4] = (uint32_t)ts; w[5] = (uint32_t)(ts >> 32);
		w[8] = (uint32_t)q.w; w[9] = (uint32_t)q.h; w[12] = (uint32_t)q.w; w[13] = (uint32_t)q.h;
	}
	event(0xdec0de00U, w, 46);
}
static void put_out(void) {                         /* finished pictures into buffers that are ours */
	while (q.nwait) {
		int i = 0;
		while (i < q.outs && !q.out_mine[i]) i++;
		if (i == q.outs) return;
		AVFrame *f = q.wait[0];
		uint8_t *y = pool + (q.out_pa[i] - POOL_PA), *c = y + q.w * q.h;
		memset(y, 0x55, (size_t)(q.w * q.h * 3 / 2));
		for (int r = 0; r < f->height; r++) memcpy(y + r * q.w, f->data[0] + r * f->linesize[0], (size_t)f->width);
		for (int r = 0; r < f->height / 2; r++) for (int x = 0; x < f->width / 2; x++) {
			c[r * q.w + 2 * x] = f->data[2][r * f->linesize[2] + x];
			c[r * q.w + 2 * x + 1] = f->data[1][r * f->linesize[1] + x];
		}
		q.out_mine[i] = 0;
		frame_event(0, i, f->pts);
		av_frame_free(&f);
		memmove(q.wait, q.wait + 1, (size_t)--q.nwait * sizeof *q.wait);
	}
	if (q.eos) { q.eos = 0; frame_event(4, 0, 0); }
}
static void drain(void) {
	AVFrame *f = av_frame_alloc();
	while (!avcodec_receive_frame(q.dec, f)) { CHECK(q.nwait < 256); q.wait[q.nwait++] = f; f = av_frame_alloc(); }
	av_frame_free(&f);
	put_out();
}
static void inputs_back(void) {                     /* a DSP that has no room for pictures keeps the data */
	while (q.nin && q.nwait < 4) {
		uint32_t w[2] = { q.in_wait[0], 0 };
		event(0xdec0de01U, w, 2);
		memmove(q.in_wait, q.in_wait + 1, (size_t)--q.nin * 4);
	}
}
static void end_session(void) {
	if (q.dec) avcodec_free_context(&q.dec);
	while (q.nwait) av_frame_free(&q.wait[--q.nwait]);
	q.live = q.inited = q.outs = q.ins = q.sets = q.nin = q.eos = 0;
	memset(q.last, 0, sizeof q.last);
}
static void take(const uint8_t *b, uint32_t len) {
	uint32_t w[64] = { 0 }, from, to, a[100];
	uint32_t ddi = b[4] | (uint32_t)b[5] << 8, proto = b[6], type = b[7], n = len - 16;
	memcpy(&from, b + 8, 4); memcpy(&to, b + 12, 4); memcpy(a, b + 16, n);
	int me = q.n++, late = q.late_ms && me >= q.silent_at ? q.late_ms : 0;
	if (me >= q.silent_at && !late) { q.stuck++; return; }
	if (me == q.close_at) { p4(RX, VS_CLOSED); return; }
	if (type == 1) {
		CHECK(n == 100 && a[0] == 0x02000026U && !to);
		q.attaches++;
		if (me == q.refuse_at) { w[0] = 5; say(0x81, from, w, 17, late); return; }
		CHECK(!q.live);                             /* only one film: the last one must have been detached */
		q.live = 1; q.from = from;
		say(0x81, from, w, 17, late);
		return;
	}
	CHECK(to == 0xd5b0U);
	if (type == 2) {
		CHECK(a[0] == from);
		if (q.live && from == q.from) end_session();
		say(0x82, from, w, 1, late);
		return;
	}
	CHECK(type == 0 && ddi != 6);
	if (ddi == 5) { q.closes++; say(0x80, from, w, 1, late); return; }
	CHECK(q.live && from == q.from);
	if (me == q.refuse_at) { w[0] = 9; say(0x80, from, w, 1, late); return; }
	switch (ddi) {
	case 9: {
		CHECK(proto == 13 && a[0] == 52 && a[3] == 0x34363268U && !a[6] && a[7] == 1 && a[9] == 1 && !a[10] && !a[13]);
		q.w = (int)a[4]; q.h = (int)a[5]; q.inited = 1;
		uint32_t hn = a[14];
		CHECK(!(q.w & 15) && !(q.h & 15) && len == 16 + 60 + ((hn + 3) & ~3U) + 4 && a[15 + (hn + 3) / 4] == 52);
		q.dec = avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_H264));
		q.dec->thread_count = 1;
		q.dec->extradata = av_mallocz(hn + 64); memcpy(q.dec->extradata, a + 15, hn); q.dec->extradata_size = (int)hn;
		CHECK(!avcodec_open2(q.dec, q.dec->codec, NULL));
		q.out_bytes = (uint32_t)(q.w * q.h * 3 / 2) + 100;
		w[1] = 52; w[2] = 8;
		w[3] = q.big ? 9 << 20 : 256 * 1024; w[4] = 4; w[5] = 8;
		w[6] = q.out_bytes; w[7] = q.less_out ? 4 : 6; w[8] = q.less_out ? 4 : 20;
		w[9] = 300001; w[10] = 1; w[11] = 1;
		w[12] = 0; w[13] = 0; w[14] = 0;
		say(0x80, from, w, 15, late);
		return; }
	case 10: {
		CHECK(proto == 5 && n == 28 && a[0] == 24 && a[2] == 0x0106e429U && a[1] < 4 && q.inited && !q.last[a[1]]);
		CHECK(a[3] >= POOL_PA && a[4] && a[4] <= POOL && a[3] - POOL_PA <= POOL - a[4] && !(a[3] & 4095));
		if (a[1] == 0) { CHECK(a[6] && a[5] == 4); q.in_pa = a[3]; q.in_bytes = a[4]; q.ins = (int)a[5]; }
		if (a[1] == 1) { CHECK(a[5] == 1 && a[4] == q.out_bytes && q.outs < OUTS); q.out_pa[q.outs] = a[3]; q.out_mine[q.outs++] = 1; }
		if (a[1] == 2) CHECK(a[5] == 1 && a[4] == 300001);
		for (int i = 0; a[1] != 1 && i < q.outs; i++) CHECK(a[3] + a[4] <= q.out_pa[i] || a[3] >= q.out_pa[i] + q.out_bytes);
		q.last[a[1]] = (int)a[6];
		say(0x80, from, w, 1, late);
		return; }
	case 12: {
		CHECK(proto == 8 && n == 36 && a[0] == 28 && a[8] == 4 && q.last[0] && q.last[1] && q.last[2]);
		CHECK(a[1] >= q.in_pa && a[3] && a[1] - q.in_pa + a[3] <= q.in_bytes && !a[6] && !a[7]);
		uint8_t *d = pool + (a[1] - POOL_PA);
		CHECK(!d[0] && !d[1] && !d[2] && d[3] == 1);
		w[1] = 4;
		int k = q.queued++;
		if (k == q.fatal_at) { frame_event(2, 0, 0); say(0x80, from, w, 3, late); return; }
		if (k == q.error_at) frame_event(1, 0, 0);
		AVPacket *pk = av_packet_alloc();
		CHECK(!av_new_packet(pk, (int)a[3]));
		memcpy(pk->data, d, a[3]);
		memset(d, 0xEE, a[3]);                      /* the player must not count on what is in there */
		pk->pts = (int64_t)((uint64_t)a[5] << 32 | a[4]);
		CHECK(avcodec_send_packet(q.dec, pk) >= 0);
		av_packet_free(&pk);
		CHECK(q.nin < 64);
		q.in_wait[q.nin++] = a[2];
		if (q.fast) { drain(); inputs_back(); say(0x80, from, w, 3, late); }        /* the events overtake the answer */
		else { say(0x80, from, w, 3, late); drain(); inputs_back(); }
		return; }
	case 13: say(0x80, from, w, 1, late); avcodec_send_packet(q.dec, NULL); q.eos = 1; drain(); inputs_back(); return;
	case 14:
		CHECK(a[0] == 2);
		q.flushes++;
		say(0x80, from, w, 1, late);
		avcodec_flush_buffers(q.dec);
		while (q.nwait) av_frame_free(&q.wait[--q.nwait]);
		q.eos = 0;
		inputs_back();
		frame_event(3, 0, 0);
		return;
	case 15: {
		int i = (int)a[0] - 0x700;
		CHECK(i >= 0 && i < q.outs && !q.out_mine[i]);
		q.given++;
		q.out_mine[i] = 1;
		say(0x80, from, w, 1, late);
		put_out(); inputs_back();
		return; }
	}
	CHECK(!"a call that must not come");
}
static void far(void) {
	if (g(ST) == VS_CLOSED && g(RX) == VS_OPENED) p4(RX, VS_CLOSED);
	if (g(ST) == VS_OPENING && g(RX) != VS_OPENED) { p4(RX, VS_OPENED); p4(RX + 16, 0); far_tail = 0; p4(ST + 12, 0); m[RX + 10] = 1; }
	if (g(ST) != VS_OPENED || g(RX) != VS_OPENED) return;
	for (;;) {
		uint32_t head = g(ST + 16), n = (head - far_tail) & (SIZE - 1);
		if (n < 16) break;
		static uint8_t b[600] __attribute__((aligned(8)));
		for (uint32_t i = 0; i < 16; i++) b[i] = m[TXD + ((far_tail + i) & (SIZE - 1))];
		uint32_t len = b[0] | (uint32_t)b[1] << 8;
		CHECK(len >= 20 && len <= 528 && b[2] == 0x11 && n >= len);
		for (uint32_t i = 16; i < len; i++) b[i] = m[TXD + ((far_tail + i) & (SIZE - 1))];
		far_tail = (far_tail + len) & (SIZE - 1);
		p4(ST + 12, far_tail);
		take(b, len);
	}
	while (nmsg && msg[0].due <= now) {              /* in order, as a ring is */
		uint32_t h = g(RX + 16), room = SIZE - 1 - ((h - g(RX + 12)) & (SIZE - 1)), k = (uint32_t)(msg[0].end - msg[0].at);
		if (k > room) break;
		for (uint32_t i = 0; i < k; i++) m[RXD + ((h + i) & (SIZE - 1))] = out[msg[0].at + (int)i];
		if (q.garbage_at >= 0 && q.queued > q.garbage_at) m[RXD + ((h + 2) & (SIZE - 1))] = 0x33;
		p4(RX + 16, (h + k) & (SIZE - 1));
		m[RX + 8] = 1;
		memmove(msg, msg + 1, (size_t)--nmsg * sizeof *msg);
		if (!nmsg) out_n = 0;
	}
}

/* ---- the kernel's side ---- */
static uint32_t rd32(void *c, uint32_t a) { CHECK(!(a & 3) && a + 4 <= sizeof m); return g(a); }
static uint8_t rd8(void *c, uint32_t a) { CHECK(a < sizeof m); return m[a]; }
static void wr32(void *c, uint32_t a, uint32_t v) { CHECK((a >= TXD && a < TXD + SIZE) || a == ST || a == ST + 16 || a == RX + 12); writes++; p4(a, v); }
static void wr8(void *c, uint32_t a, uint8_t v) { CHECK((a >= TXD && a < TXD + SIZE) || (a >= ST + 4 && a <= ST + 10 && a != ST + 7) || (a >= RX + 8 && a <= RX + 10)); writes++; m[a] = v; }
static void fence(void *c) {}
static void kick(void *c) { if (q.fast) far(); }
static void sleep_ms(void *c, uint32_t ms) { while (ms--) { now++; if (real_time && !(now & 7)) usleep(900);     /* Windows makes 15 ms of it */ far(); } }
static uint64_t clock_ms(void *c) { return now; }
static uint32_t cleaned_at, cleaned_n, dropped_at;
static void clean(void *c, uint32_t at, uint32_t n) { CHECK(at + n <= POOL); cleaned_at = at; cleaned_n = n; }
static void drop(void *c, uint32_t at, uint32_t n) { CHECK(at + n <= POOL); dropped_at = at; }
static const leo_vdec_io io = { 0, rd32, wr32, rd8, wr8, fence, kick, sleep_ms, clock_ms };
static leo_vdec v;
static leo_vdec_session s;
static uint32_t token;

static void item(uint32_t id, uint32_t off, uint32_t n) { p4(0xd0 + id * 16, 1); p4(0xd0 + id * 16 + 4, off); p4(0xd0 + id * 16 + 8, n); }
static void no_faults(void) { q.silent_at = 1 << 30; q.refuse_at = q.fatal_at = q.error_at = q.close_at = q.garbage_at = -1; q.late_ms = q.fast = q.less_out = q.big = q.stuck = 0; q.n = q.queued = q.given = q.flushes = q.closes = q.attaches = 0; }
static void fresh(const char *what) {
	name = what;
	end_session();
	memset(m, 0, sizeof m); memset(&v, 0, sizeof v); memset(&s, 0, sizeof s); memset(&q, 0, sizeof q);
	no_faults();
	nmsg = out_n = 0; far_tail = 0; now = 1000; writes = 0;
	item(13, 0x3000, 2048); item(85, 0x4000, 32); p4(0x4000, 0x129); p4(0x4004, 0x8010029); p4(0x4008, 0x8000001);
	strcpy((char *)m + 0x3000 + 32 * 42, "DAL_AQ_VID"); p4(0x3000 + 32 * 42 + 20, 42); p4(0x3000 + 32 * 42 + 24, 1); p4(0x3000 + 32 * 42 + 28, 1);
	item(14 + 42, ST, 40); item(338 + 42, TXD, 16384);
	/* the sound's channel, open; wr32/wr8 fail on any write to it */
	strcpy((char *)m + 0x3000 + 32 * 43, "DAL_AQ_AUD"); p4(0x3000 + 32 * 43 + 20, 43); p4(0x3000 + 32 * 43 + 24, 1); p4(0x3000 + 32 * 43 + 28, 1);
	item(14 + 43, AUD, 40); item(338 + 43, 0xc000, 16384); p4(AUD, VS_OPENED); p4(AUD + 20, VS_OPENED);
	s.v =&v; s.io = &io; s.clean = clean; s.drop = drop; s.pool = POOL_PA; s.poolBytes = POOL;
}

/* ---- the clips of the serial command, the same loop ---- */
static uint32_t crc(const uint8_t *p, int row, int w, int h) {
	static uint32_t t[256];
	if (!t[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xedb88320U : 0); t[i] = c; }
	uint32_t c = ~0U;
	for (int y = 0; y < h; y++, p += row) for (int x = 0; x < w; x++) c = c >> 8 ^ t[(c ^ p[x]) & 255];
	return ~c;
}
static int run_clip(int n, int *right) {
	const VdecClip *k = &vdecClips[n];
	leo_vdec_picture p;
	uint32_t next = 0, at = 0, quiet = 0;
	int ended = 0, r = leo_vs_open(&s, 0x56440000U + (++token << 4), k->head, k->headBytes);
	*right = 0;
	while (!r && !ended) {
		if (next < k->count) {
			int slot = leo_vs_slot(&s);
			if (slot < 0 && slot != VDEC_BUSY) { r = slot; break; }
			if (slot >= 0) {
				uint32_t lead = next ? 0 : k->headBytes, len = k->sizes[next];
				uint8_t *to = pool + s.part[0].at + (uint32_t)slot * s.part[0].bytes;
				memcpy(to, k->head, lead); memcpy(to + lead, k->data + at, len);
				if ((r = leo_vs_send(&s, (uint32_t)slot, len + lead, 1000 + k->order[next] * 33U, 0)) != 0) break;
				CHECK(cleaned_at == s.part[0].at + (uint32_t)slot * s.part[0].bytes && cleaned_n == len + lead);
				at += len;
				if (++next == k->count && (r = leo_vs_finish(&s)) != 0) break;
				continue;
			}
		}
		uint32_t kind = leo_vs_next(&s, 50, &p);
		quiet = kind == VDEC_NONE ? quiet + 50 : 0;
		if (quiet > 3000) { r = VDEC_SILENT; break; }
		if (kind == VDEC_END) ended = 1;
		else if (kind == VDEC_FAILED) r = s.why;
		else if (kind == VDEC_FRAME) {
			uint8_t *y = pool + s.part[1].at + p.index * s.part[1].bytes;
			uint32_t i = (p.tsLo - 1000) / 33;
			CHECK(i < k->count && dropped_at == s.part[1].at + p.index * s.part[1].bytes);
			*right += crc(y, (int)s.film.width, (int)k->w, (int)k->h) == k->sums[i][0] && crc(y + s.film.width * s.film.height, (int)s.film.width, (int)k->w, (int)k->h / 2) == k->sums[i][1];
			r = leo_vs_give(&s, p.index);
		}
	}
	leo_vs_close(&s);
	return r;
}
static void core(void) {
	int right;
	for (int fast = 0; fast < 2; fast++) for (int n = 0; n < 2; n++) {
		fresh("clip"); q.fast = fast;
		CHECK(run_clip(n, &right) == 0 && right == (int)vdecClips[n].count && !q.live && !s.zombie && !s.open && !v.owed);
		q.less_out = 1;
		CHECK(run_clip(n, &right) == 0 && right == (int)vdecClips[n].count && s.part[1].count == 4);
		for (int i = 0; i < 20; i++) CHECK(run_clip(i & 1, &right) == 0 && right == (int)vdecClips[i & 1].count);
	}
	/* silence at each message, then a DSP that is well again, one that answers late, and one that stays silent */
	for (int at = 0; at < 24; at++) {
		fresh("silent at a message"); q.silent_at = at;
		uint64_t b = now;
		int r = run_clip(0, &right);
		CHECK(r == VDEC_SILENT && now - b < 8000 && !v.dead && !s.open);
		int held = s.zombie, was = q.attaches;
		CHECK(held == (at > 0));
		CHECK(run_clip(0, &right) == VDEC_SILENT);
		if (held) CHECK(q.attaches == was);         /* nothing new is begun while the pool may still be written to */
		no_faults();
		if (!at) q.live = 0;
		CHECK(run_clip(0, &right) == 0 && right == 12 && !s.zombie);
		fresh("late answers"); q.silent_at = at; q.late_ms = 2600;
		r = run_clip(0, &right);
		CHECK(r == VDEC_SILENT);
		q.late_ms = 0; q.silent_at = 1 << 30;
		sleep_ms(0, 6000);
		if (q.live && !s.zombie) end_session();     /* an attach whose answer came too late: a session without any buffer */
		r = run_clip(0, &right);
		if (r) { sleep_ms(0, 3000); r = run_clip(0, &right); }
		CHECK(r == 0 && right == 12);
	}
	for (int at = 0; at < 24; at++) {
		fresh("refused"); q.refuse_at = at;
		int r = run_clip(0, &right);
		CHECK(r == VDEC_REFUSED && !s.zombie && !v.dead);
		no_faults();
		CHECK(run_clip(0, &right) == 0 && right == 12);
		fresh("the DSP closes the channel"); q.close_at = at;
		CHECK(run_clip(0, &right) == VDEC_DAMAGED && v.dead);
		int w = writes;
		CHECK(run_clip(0, &right) == VDEC_DEAD && writes == w);
	}
	fresh("fatal"); q.fatal_at = 5;
	CHECK(run_clip(0, &right) == VDEC_REFUSED && !s.zombie && !q.live);
	no_faults(); CHECK(run_clip(0, &right) == 0 && right == 12);
	fresh("one bad picture"); q.error_at = 5; CHECK(run_clip(0, &right) == 0 && s.errors == 1 && right == 12);
	fresh("damaged message"); q.garbage_at = 3; CHECK(run_clip(0, &right) == VDEC_DAMAGED && v.dead);
	fresh("too little memory"); q.big = 1; CHECK(run_clip(0, &right) == VDEC_NO_MEMORY && !s.zombie && !q.live && !v.dead);
	fresh("no sound yet"); p4(0x4000, 0); CHECK(run_clip(0, &right) == VDEC_NOT_READY && !writes); p4(0x4000, 0x129); CHECK(run_clip(0, &right) == 0);
#ifdef LEO_VDEC_H_RESET
	fresh("sound's channel closed"); p4(AUD + 20, VS_CLOSED);
	CHECK(run_clip(0, &right) == VDEC_NOT_READY && leo_vdec_run(&v, &io, 0x56440010U, 0) == VDEC_NOT_READY && !writes);
	p4(AUD + 20, VS_OPENED); p4(AUD, VS_OPENING); CHECK(leo_vdec_run(&v, &io, 0x56440010U, 0) == VDEC_NOT_READY && !writes);
	p4(AUD, VS_OPENED); p4(0x3000 + 32 * 43 + 28, 0); CHECK(leo_vdec_run(&v, &io, 0x56440010U, 0) == VDEC_NOT_READY && !writes);
	p4(0x3000 + 32 * 43 + 28, 1); CHECK(run_clip(0, &right) == 0 && right == 12);
	fresh("the modem has crashed"); p4(0x4004, 0x8010069); CHECK(run_clip(0, &right) == VDEC_RESET && leo_vdec_run(&v, &io, 0x56440010U, 0) == VDEC_RESET && !writes);
	fresh("the DSP has crashed"); p4(0x4008, 0x8000041); CHECK(run_clip(0, &right) == VDEC_RESET && !writes);
	fresh("a rest after opening"); { uint64_t b = now; CHECK(leo_vdec_run(&v, &io, 0x56440010U, 0) == 0 && now - b >= 100 && now - b < 200); b = now; CHECK(leo_vdec_run(&v, &io, 0x56440020U, 360) == 0 && now - b < 50 && v.reqValid); }
	puts("safe start: ALL OK");
#endif
	fresh("first contact"); CHECK(leo_vdec_run(&v, &io, 0x56440010U, 0) == VDEC_OK && !q.live && q.closes == 1);
	/* headers: cut and changed ones never read outside */
	name = "headers";
	for (int n = 0; n < 2; n++) {
		const VdecClip *k = &vdecClips[n];
		for (uint32_t c = 0; c <= k->headBytes; c++) {
			uint8_t *h = malloc(c ? c : 1); const uint8_t *u; leo_sps f;
			memcpy(h, k->head, c);
			uint32_t len = leo_nal_find(h, c, 7, &u);
			if (len) leo_sps_read(u, len, &f);
			for (int i = 0; i < 300 && c > 6; i++) {
				memcpy(h, k->head, c);
				h[5 + rand() % (c - 5)] = (uint8_t)rand(); h[5 + rand() % (c - 5)] ^= (uint8_t)(1 << rand() % 8);
				len = leo_nal_find(h, c, 7, &u);
				if (len && leo_sps_read(u, len, &f)) CHECK(f.width <= 4096 && f.height <= 4096 && f.left + f.shown_w <= f.width && f.top + f.shown_h <= f.height);
			}
			free(h);
		}
		leo_sps f; const uint8_t *u; uint32_t len = leo_nal_find(k->head, k->headBytes, 7, &u);
		CHECK(leo_sps_read(u, len, &f) && f.shown_w == k->w && f.shown_h == k->h);
	}
	puts("session: ALL OK");
}

/* ---- what the kernel's client does, for hd2vdec.c ---- */
static int opened, refuse_client;
static void *way_open(void) { if (opened || refuse_client) return NULL; opened = 1; return &s; }
static void way_close(void *c) { CHECK(opened); leo_vs_close(&s); opened = 0; }
static int way_call(void *c, int what, const uint64_t *in, int nin, const void *head, int bytes, uint64_t *o, int no) {
	int r = 0; leo_vdec_picture p;
	switch (what) {
	case HD2VDEC_OPEN:
		CHECK(no == 11 && bytes <= HD2VDEC_HEAD);
		memset(o, 0, 88);
		r = leo_vs_open(&s, 0x56440000U + ((++token & 0xfff) << 4), head, (uint32_t)bytes);
		o[10] = HD2VDEC_INTERFACE;
		if (!r) { o[1] = (uintptr_t)(pool + s.part[0].at); o[2] = s.part[0].count; o[3] = s.part[0].bytes; o[4] = (uintptr_t)(pool + s.part[1].at); o[5] = s.part[1].count; o[6] = s.part[1].bytes; o[7] = s.film.width; o[8] = s.film.height; o[9] = s.queueMax; }
		break;
	case HD2VDEC_SLOT: r = leo_vs_slot(&s); break;
	case HD2VDEC_SEND: CHECK(nin == 3); r = leo_vs_send(&s, (uint32_t)in[0], (uint32_t)in[1], (uint32_t)in[2], (uint32_t)(in[2] >> 32)); break;
	case HD2VDEC_NEXT: r = (int)leo_vs_next(&s, (uint32_t)in[0], &p); o[1] = p.index; o[2] = (uint64_t)p.tsHi << 32 | p.tsLo; o[3] = p.concealed; o[4] = s.flying; break;
	case HD2VDEC_GIVE: r = leo_vs_give(&s, (uint32_t)in[0]); break;
	case HD2VDEC_FINISH: r = leo_vs_finish(&s); break;
	case HD2VDEC_FLUSH: r = leo_vs_flush(&s); break;
	default: return 1;
	}
	o[0] = (uint64_t)(int64_t)r;
	return 0;
}
static const hd2vdec_way pc = { way_open, way_call, way_close };

/* ---- the player ---- */
static int f_read(void *c, int64_t at, uint8_t *to, int n) { FILE *f = c; fseeko(f, at, SEEK_SET); return (int)fread(to, 1, (size_t)n, f); }
static void f_release(void *c) { fclose(c); }
static tube_source src(const char *path) {
	FILE *f = fopen(path, "rb");
	if (!f) { printf("no %s\n", path); exit(2); }
	fseeko(f, 0, SEEK_END);
	return (tube_source){ f_read, NULL, f_release, ftello(f), f, NULL };
}
static int parts;                                    /* 1 = with the index of long films */
static int f_part(void *c, int64_t at, uint8_t *to, int n) { return !to || f_read(c, at, to, n) == n; }
typedef struct { double at[4000]; uint32_t sum[4000]; int n; tube_stats st; double secs; uint32_t waited; } film;
/* Every picture, in the order of showing. JUMP >= 0: after 40 pictures to there. READY > 0: after so many pictures the sound "has run". */
static void watch(film *r, const char *path, int dsp, double jump, int most, int ready) {
	const char *why;
	hd2vdec_the_way = dsp ? &pc : NULL;
	real_time = 1;
	double b = wall(); uint64_t w = now;
	tube_source pic = src(path), snd = { 0 };
	if (parts) { pic.part = snd.part = f_part; snd.ctx = pic.ctx; }
	tube *t = tube_open(pic, snd, 0, 1, &why);
	CHECK(t && !t->x == !parts);
	r->n = 0;
	for (int idle = 0; r->n < most;) {
		int first = -1; double when = 0; tube_picture p;
		pthread_mutex_lock(&t->lock);
		for (int i = 0; i < SLOTS; i++) if (t->state[i] == 1 && (first < 0 || t->when[i] < when)) { first = i; when = t->when[i]; }
		int end = t->v_end && first < 0;
		pthread_mutex_unlock(&t->lock);
		if (end) break;
		if (first < 0) { usleep(1000); CHECK(++idle < 20000); continue; }
		idle = 0;
		CHECK(tube_take(t, when, &p) && fabs(p.at - when) < 1e-6);
		r->at[r->n] = p.at; r->sum[r->n++] = crc(p.pixels, p.row, p.width * 4, p.height);
		tube_give(t, p.slot);
		if (r->n == ready) p4(0x4000, 0x129);
		if (jump >= 0 && r->n == 40) { tube_seek(t, jump); jump = -1; }
	}
	tube_look(t, &r->st);
	tube_close(t);
	r->secs = wall() - b; r->waited = (uint32_t)(now - w);
	real_time = 0;
	CHECK(!opened);
}
static void same(const film *a, const film *b, const char *what, int decoder) {
	int bad = a->n != b->n || a->st.dsp != decoder || a->st.picture_error;
	for (int i = 0; i < a->n && i < b->n; i++) if (fabs(a->at[i] - b->at[i]) > 1e-6 || a->sum[i] != b->sum[i]) { printf("picture %d: %.4f %08x, wanted %.4f %08x\n", i, a->at[i], a->sum[i], b->at[i], b->sum[i]); bad = 1; break; }
	printf("%s %s: %d pictures, wanted %d; decoder %d, error %d, %.1f s, %u waits of 1 ms\n", bad ? "FAIL" : "ok  ", what, a->n, b->n, a->st.dsp, a->st.dsp_error, a->secs, a->waited);
	if (bad) exit(1);
}
static film a, b, c;
int main(int n, char **f) {
	setvbuf(stdout, NULL, _IONBF, 0);
	av_log_set_level(AV_LOG_QUIET);
	CHECK(!posix_memalign((void **)&pool, 4096, POOL));
	core();
	for (int i = 1; i < n; i++) {
		printf("%s\n", f[i]);
		watch(&b, f[i], 0, -1, 600, 0);
		CHECK(b.st.dsp == 0 && b.n > 100);
		for (int fast = 0; fast < 2; fast++) {
			fresh("film"); q.fast = fast; watch(&a, f[i], 1, -1, 600, 0);
			same(&a, &b, fast ? "through the DSP, its messages early" : "through the DSP", 1);
			CHECK(q.queued >= a.n && !q.live);
		}
		fresh("few pictures"); q.less_out = 1; watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "with the fewest buffers", 1);
		fresh("jump"); watch(&c, f[i], 0, 9.3, 400, 0); watch(&a, f[i], 1, 9.3, 400, 0); same(&a, &c, "a jump", 1); CHECK(q.flushes == 1);
		fresh("later"); p4(0x4000, 0); watch(&a, f[i], 1, -1, 600, 60); same(&a, &b, "the sound runs later: changes at a key picture", 1);
		fresh("never"); p4(0x4000, 0); watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "the sound never runs", 0);
		fresh("busy"); refuse_client = 1; watch(&a, f[i], 1, -1, 600, 0); refuse_client = 0; same(&a, &b, "no decoder offered", 0);
		fresh("silent"); q.silent_at = 90; watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "DSP goes silent", -1);
		CHECK(s.zombie);
		int was = q.attaches;
		watch(&a, f[i], 1, -1, 200, 0); CHECK(a.st.dsp == 0 && a.n == 200 && q.attaches == was); puts("ok   the next film plays without it while the DSP is silent");
		no_faults(); watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "and with it when it answers again", 1);
		fresh("fatal"); q.fatal_at = 90; watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "DSP reports a fatal error", -1);
		fresh("refuses"); q.refuse_at = 200; watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "DSP refuses", -1);
		no_faults(); watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "the film after that", 1);
		fresh("closes"); q.close_at = 200; watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "DSP closes the channel", -1);
	}
	for (int i = 1; i < n; i++) {
		mp4_index *x;
		FILE *g = fopen(f[i], "rb");
		fseeko(g, 0, SEEK_END);
		x = index_open(f_part, g, g, ftello(g));
		printf("with the index of long films: %s%s\n", f[i], x ? "" : " not possible with this one");
		if (x) index_close(x);
		fclose(g);
		if (!x) continue;
		parts = 1;
		watch(&b, f[i], 0, -1, 600, 0); CHECK(b.st.dsp == 0 && b.n > 100);
		fresh("index"); watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "through the DSP", 1);
		watch(&c, f[i], 0, 9.3, 400, 0); fresh("index, jump"); watch(&a, f[i], 1, 9.3, 400, 0); same(&a, &c, "a jump", 1);
		fresh("index, silent"); q.silent_at = 90; watch(&a, f[i], 1, -1, 600, 0); same(&a, &b, "DSP goes silent", -1);
		parts = 0;
	}
	puts("CHAIN OK");
	return 0;
}
