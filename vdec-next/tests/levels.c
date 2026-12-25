/* levels FILM ...   processor time of FFmpeg for each saving level of tube.c, on a PC. Only the ratios say something about the phone. */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/cpu.h>
#include <stdio.h>
#include <time.h>
static double spent(void) { struct timespec t; clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static int take(void *c, uint8_t *to, int n) { int k = (int)fread(to, 1, (size_t)n, c); return k ? k : AVERROR_EOF; }
static int64_t go(void *c, int64_t at, int how) {
	if (how & AVSEEK_SIZE) { long was = ftell(c), n; fseek(c, 0, SEEK_END); n = ftell(c); fseek(c, was, SEEK_SET); return n; }
	return fseek(c, (long)at, how & 3) ? -1 : ftell(c);
}
static int run(const char *path, int level, double *secs, int *w, int *h, int *sent) {
	AVFormatContext *f = NULL; AVPacket *p = av_packet_alloc(); AVFrame *fr = av_frame_alloc(); int n = 0;
	FILE *in = fopen(path, "rb");                   /* this FFmpeg has no file protocol */
	f = avformat_alloc_context();
	f->pb = avio_alloc_context(av_malloc(65536), 65536, 0, in, take, NULL, go);
	if (!in || avformat_open_input(&f, NULL, NULL, NULL) < 0) return 0;
	int v = av_find_best_stream(f, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
	const AVCodec *c = avcodec_find_decoder(f->streams[v]->codecpar->codec_id);
	AVCodecContext *d = avcodec_alloc_context3(c);
	avcodec_parameters_to_context(d, f->streams[v]->codecpar);
	d->thread_count = 1; d->flags2 |= AV_CODEC_FLAG2_FAST;
	d->skip_loop_filter = level >= 2 ? AVDISCARD_ALL : level == 1 ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
	d->skip_frame = level >= 4 ? AVDISCARD_NONKEY : level == 3 ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
	avcodec_open2(d, c, NULL);
	*secs = 0; *sent = 0;
	for (int end = 0; !end;) {
		int e = av_read_frame(f, p);
		if (e >= 0 && p->stream_index != v) { av_packet_unref(p); continue; }
		double b = spent();
		avcodec_send_packet(d, e < 0 ? NULL : p);
		while (!avcodec_receive_frame(d, fr)) { n++; av_frame_unref(fr); }
		*secs += spent() - b;
		if (e < 0) end = 1; else { ++*sent; av_packet_unref(p); }
	}
	*w = d->width; *h = d->height;
	avcodec_free_context(&d); avformat_close_input(&f); av_packet_free(&p); av_frame_free(&fr);
	return n;
}
int main(int n, char **a) {
	av_log_set_level(AV_LOG_QUIET);
	if (n > 1 && a[1][0] == '-') { av_force_cpu_flags(0); n--; a++; puts("plain C, no assembler"); }
	for (int i = 1; i < n; i++) for (int l = 0; l < 4; l++) {
		double best = 1e9, s; int w, h, k, got = 0;
		for (int r = 0; r < 3; r++) { got = run(a[i], l, &s, &w, &h, &k); if (s < best) best = s; }
		if (!got) { printf("%s: nothing\n", a[i]); break; }
		printf("%dx%d level %d: %.3f ms a coded picture, %d of %d shown\n", w, h, l, best * 1000 / k, got, k);
	}
	return 0;
}
