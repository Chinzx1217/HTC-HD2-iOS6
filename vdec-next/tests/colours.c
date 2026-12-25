/* colours FILM ...: the colour matrix as the container's parameters say it (as tube.c opens a film) and as the decoded pictures say it */
#include "../app/tube.c"
#include <stdio.h>
const hd2vdec_way *hd2vdec_the_way;
hd2vdec *hd2vdec_open(const uint8_t *e, int n, int *w) { return NULL; }
void hd2vdec_close(hd2vdec *d) {}
int hd2vdec_error(hd2vdec *d) { return 0; }
int hd2vdec_send(hd2vdec *d, const uint8_t *p, int n, int k, int64_t a) { return -1; }
int hd2vdec_next(hd2vdec *d, int ms, hd2vdec_picture *p) { return HD2_FAILED; }
void hd2vdec_give(hd2vdec *d, int i) {}
int hd2vdec_finish(hd2vdec *d) { return 0; }
int hd2vdec_flush(hd2vdec *d) { return 0; }
static int f_read(void *c, int64_t at, uint8_t *to, int n) { FILE *f = c; fseeko(f, at, SEEK_SET); return (int)fread(to, 1, (size_t)n, f); }
static void f_release(void *c) { fclose(c); }
int main(int n, char **a) {
	for (int i = 1; i < n; i++) {
		FILE *f = fopen(a[i], "rb");
		if (!f) return 2;
		fseeko(f, 0, SEEK_END);
		tube *t = calloc(1, sizeof *t);
		t->v.src = (tube_source){ f_read, NULL, f_release, ftello(f), f, NULL };
		if (open_input(&t->v, AVMEDIA_TYPE_VIDEO)) return 3;
		const AVCodecParameters *c = t->v.st->codecpar;
		printf("%s: %dx%d profile %d level %d reorder %d, container says matrix %d range %d\n", a[i], c->width, c->height, c->profile, c->level, c->video_delay, c->color_space, c->color_range);
		AVPacket *p = av_packet_alloc(); AVFrame *g = av_frame_alloc();
		for (int k = 0; k < 5 && !av_read_frame(t->v.f, p); av_packet_unref(p)) {
			if (p->stream_index != t->v.st->index || avcodec_send_packet(t->v.dec, p)) continue;
			while (!avcodec_receive_frame(t->v.dec, g)) printf("  picture %d: matrix %d range %d format %d type %c, corner %d %d %d\n", k++, g->colorspace, g->color_range, g->format, av_get_picture_type_char(g->pict_type), g->data[0][0], g->data[1][0], g->data[2][0]);
		}
		shut(&t->v);
	}
	return 0;
}
