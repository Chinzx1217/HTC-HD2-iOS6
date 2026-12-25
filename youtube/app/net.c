/* net.c: see net.h */
#include "net.h"
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#define AGENT "OldVideoList/1.0"
enum { ROOM = 12 << 20, BACK = 512 << 10, NEAR = 128 << 10, READERS = 2, WORKERS = 2, PIECE = 384 << 10, SMALL = 128 << 10, HEAD = 8192, BLOCK = 16 << 10, BLOCKS = 2048 };
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static double wall(void) {
	struct timeval t;
	gettimeofday(&t, NULL);
	return t.tv_sec + t.tv_usec * 1e-6;
}

/* ---- one connection ---- */
typedef struct {
	int fd, status, chunked;
	int64_t length, total;                          /* of this answer, -1 = not said; of the whole file */
	char goal[600];                                 /* of a redirect */
	char head[HEAD];
	int have, at;                                   /* bytes behind the head that came with it */
	int64_t left;                                   /* of the chunk */
	int first, keep;                                /* keep: may be asked again */
} line;

/* bytes, 0 at the end, -1 broken, -2 out of time. *STOP ends it within a quarter of a second. */
static int take(int fd, char *to, int n, double until, volatile int *stop) {
	for (;;) {
		if (stop && *stop) return -1;
		struct pollfd p = { fd, POLLIN, 0 };
		int r = poll(&p, 1, 250);
		if (r > 0) {
			r = (int)recv(fd, to, n, 0);
			if (r >= 0) return r;
			if (errno != EAGAIN && errno != EINTR) return -1;
		} else if (r < 0 && errno != EINTR) return -1;
		if (wall() > until) return -2;
	}
}

static int dial(const char *host, const char *port, double until, volatile int *stop) {
	struct addrinfo want = { 0 }, *all = NULL;
	want.ai_socktype = SOCK_STREAM;
	want.ai_family = AF_INET;
	if (getaddrinfo(host, port, &want, &all)) return -1;
	int fd = -1;
	for (struct addrinfo *a = all; a && fd < 0; a = a->ai_next) {
		fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
		if (fd < 0) continue;
#ifdef SO_NOSIGPIPE
		int one = 1;
		setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
		int room = 256 << 10;                       /* the servers are far away */
		setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &room, sizeof room);
		fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
		int good = !connect(fd, a->ai_addr, a->ai_addrlen);
		double end = wall() + 10 < until ? wall() + 10 : until;
		while (!good && errno == EINPROGRESS && wall() < end && !(stop && *stop)) {
			struct pollfd p = { fd, POLLOUT, 0 };
			if (poll(&p, 1, 250) <= 0) { errno = EINPROGRESS; continue; }
			int e = 1;
			socklen_t l = sizeof e;
			getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &l);
			good = !e;
			break;
		}
		if (!good) { close(fd); fd = -1; }
	}
	freeaddrinfo(all);
	return fd;
}

static const char *field(const char *head, const char *name) {
	size_t n = strlen(name);
	for (const char *p = strstr(head, "\r\n"); p && p[2]; p = strstr(p + 2, "\r\n"))
		if (!strncasecmp(p + 2, name, n) && p[2 + n] == ':') { p += 3 + n; while (*p == ' ') p++; return p; }
	return NULL;
}

/* 0 or < 0 as net_get. FROM < 0: the whole file. TO > 0: up to there, and the connection C may be used again. */
static int ask(line *c, const char *url, int64_t from, int64_t to, double until, volatile int *stop) {
	char host[256], port[8] = "80", text[1200];
	const int fd = c->keep ? c->fd : -1;
	memset(c, 0, sizeof *c);
	c->fd = fd;
	if (strncmp(url, "http://", 7)) return -3;
	const char *h = url + 7, *path = h + strcspn(h, "/?");
	size_t n = path - h;
	if (!n || n >= sizeof host || strlen(url) > 580) return -3;
	memcpy(host, h, n); host[n] = 0;
	char where[256];
	strcpy(where, host);
	char *colon = strchr(host, ':');
	if (colon) { *colon = 0; snprintf(port, sizeof port, "%s", colon + 1); }
	if (fd < 0) c->fd = dial(host, port, until, stop);
	if (c->fd < 0) return -1;
	int k = snprintf(text, sizeof text, "GET %s%s HTTP/1.1\r\nHost: %s\r\nUser-Agent: " AGENT "\r\nAccept: */*\r\nConnection: %s\r\n", *path == '/' ? "" : "/", path, where, to > 0 ? "keep-alive" : "close");
	if (from >= 0) k += snprintf(text + k, sizeof text - k, "Range: bytes=%lld-", (long long)from);
	if (to > 0) k += snprintf(text + k, sizeof text - k, "%lld", (long long)to - 1);
	if (from >= 0) k += snprintf(text + k, sizeof text - k, "\r\n");
	k += snprintf(text + k, sizeof text - k, "\r\n");
	for (int sent = 0; sent < k;) {
		int r = (int)send(c->fd, text + sent, k - sent, MSG_NOSIGNAL);
		if (r > 0) sent += r;
		else if (errno != EAGAIN || wall() > until) return -1;
		else usleep(20000);
	}
	for (char *end = NULL; !end;) {
		if (c->have >= HEAD - 1) return -3;
		int r = take(c->fd, c->head + c->have, HEAD - 1 - c->have, until, stop);
		if (r <= 0) return r == -2 ? -2 : -3;
		c->have += r;
		c->head[c->have] = 0;
		end = strstr(c->head, "\r\n\r\n");
		if (end) { c->at = (int)(end + 4 - c->head); end[2] = 0; }
	}
	if (sscanf(c->head, "HTTP/%*d.%*d %d", &c->status) != 1) return -3;
	const char *f = field(c->head, "Content-Length");
	c->length = f ? atoll(f) : -1;
	c->total = c->status == 200 ? c->length : -1;
	if ((f = field(c->head, "Content-Range")) && (f = strchr(f, '/'))) c->total = atoll(f + 1);
	if ((f = field(c->head, "Transfer-Encoding"))) c->chunked = !strncasecmp(f, "chunked", 7);
	c->first = 1;
	c->keep = to > 0 && c->status == 206 && !c->chunked && c->length == to - from && !((f = field(c->head, "Connection")) && !strncasecmp(f, "close", 5));
	if (c->status / 100 == 3 && (f = field(c->head, "Location"))) {
		int l = (int)strcspn(f, "\r\n");
		if (*f == '/') snprintf(c->goal, sizeof c->goal, "http://%s%.*s", where, l, f);
		else snprintf(c->goal, sizeof c->goal, "%.*s", l, f);
	}
	return 0;
}

static int raw(line *c, char *to, int n, double until, volatile int *stop) {
	if (c->at < c->have) {
		if (n > c->have - c->at) n = c->have - c->at;
		memcpy(to, c->head + c->at, n);
		c->at += n;
		return n;
	}
	return take(c->fd, to, n, until, stop);
}

static int body(line *c, char *to, int n, double until, volatile int *stop) {
	if (!c->chunked) return raw(c, to, n, until, stop);
	if (!c->left) {
		char size[32];
		int k = 0, r;
		if (!c->first) for (int i = 0; i < 2; i++) if ((r = raw(c, size, 1, until, stop)) <= 0) return r ? r : -1;
		c->first = 0;
		while ((r = raw(c, size + k, 1, until, stop)) == 1 && size[k] != '\n') if (++k >= 31) return -1;
		if (r <= 0) return r ? r : -1;
		size[k] = 0;
		c->left = strtoll(size, NULL, 16);
		if (c->left <= 0) return c->left ? -1 : 0;
	}
	int r = raw(c, to, c->left < n ? (int)c->left : n, until, stop);
	if (r > 0) c->left -= r;
	return r ? r : -1;
}

static void hang_up(line *c) { if (c->fd >= 0) close(c->fd); c->fd = -1; c->keep = 0; }

int net_get(const char *url, int seconds, int max, char **data, int *bytes, char *where, int head_only) {
	double until = wall() + seconds;
	char now[600];
	line *c = calloc(1, sizeof *c);
	int r = -3;
	if (data) *data = NULL;
	if (bytes) *bytes = 0;
	if (!c) return -3;
	snprintf(now, sizeof now, "%s", url);
	for (int hop = 0; hop < 5; hop++) {
		r = ask(c, now, -1, 0, until, NULL);
		if (r < 0) { hang_up(c); break; }
		r = c->status;
		if (c->goal[0]) {
			snprintf(now, sizeof now, "%s", c->goal);
			hang_up(c);
			if (head_only) break;
			continue;
		}
		if (!head_only && data) {
			int room = 65536, have = 0, k = 0;
			char *d = malloc(room + 1);
			while (d && (k = body(c, d + have, room - have, until, NULL)) > 0) {
				have += k;
				if (c->length >= 0 && !c->chunked && have >= c->length) { k = 0; break; }
				if (have == room) {
					if (room >= max) { k = -3; break; }
					char *more = realloc(d, (room *= 2) + 1);
					if (!more) { free(d); d = NULL; break; }
					d = more;
				}
			}
			if (!d || k < 0 || (c->length > have && !c->chunked)) { free(d); r = k == -2 ? -2 : -3; }
			else { d[have] = 0; *data = d; if (bytes) *bytes = have; }
		}
		hang_up(c);
		break;
	}
	free(c);
	if (where) snprintf(where, 600, "%s", now);
	return r;
}

/* ---- a film ---- */
typedef struct { net_film *f; int64_t at, wants; int used, stop, need; } reader;

struct net_film {
	pthread_mutex_t lock;
	pthread_cond_t wake;
	pthread_t thread;
	char url[600];
	line *ready;                                    /* open already, from byte 0 */
	uint8_t *mem;                                   /* a ring: byte N of the file is at N % ROOM */
	int64_t size, from, to;                         /* what is there without a hole */
	int64_t next;                                   /* the first byte that nobody loads yet */
	struct { int64_t got, end; volatile int cut; } w[WORKERS];               /* the piece of each connection; cut: leave it */
	int refs, threads, broken, drops;
	volatile int stop;
	double rate, since;
	int64_t came;
	reader r[READERS];
	/* pieces of the film's head, apart from the ring: only what index.c asks for */
	uint8_t *block[BLOCKS];
	uint8_t want[BLOCKS];                           /* 0 no or there, 1 soon, 2 now, 3 on the way */
	int urgent, waiting;                            /* how many of 2, of 1 */
};

static void drop(net_film *f) {                     /* locked; unlocks */
	int left = --f->refs;
	if (left == f->threads) { f->stop = 1; pthread_cond_broadcast(&f->wake); }        /* only the threads still hold it */
	pthread_mutex_unlock(&f->lock);
	if (left) return;
	pthread_mutex_destroy(&f->lock);
	pthread_cond_destroy(&f->wake);
	if (f->ready) hang_up(f->ready);
	free(f->ready);
	free(f->mem);
	for (int i = 0; i < BLOCKS; i++) free(f->block[i]);
	free(f);
}

static int64_t room_until(net_film *f) {            /* locked: the thread may load up to here */
	int64_t low = f->to;
	for (int i = 0; i < READERS; i++) {
		reader *r = &f->r[i];
		if (r->used && !r->stop && r->at >= f->from && r->at < low) low = r->at;
	}
	low = low - BACK > f->from ? low - BACK : f->from;
	return low + ROOM < f->size ? low + ROOM : f->size;
}

static void begin_at(net_film *f, int64_t at) {     /* locked */
	f->from = f->to = f->next = at;
	f->broken = 0;
	for (int i = 0; i < WORKERS; i++) { f->w[i].got = f->w[i].end = 0; f->w[i].cut = 1; }
	pthread_cond_broadcast(&f->wake);
}

static void count_up(net_film *f) {                 /* locked: how far is it without a hole? */
	int64_t to = f->next, high = f->from;
	for (int i = 0; i < WORKERS; i++) if (f->w[i].end) {
		if (f->w[i].got < f->w[i].end && f->w[i].got < to) to = f->w[i].got;
		if (f->w[i].got > high) high = f->w[i].got;
	}
	f->to = to;
	if (high - f->from > ROOM) f->from = high - ROOM;
}

static int wanted(net_film *f) {                    /* locked: the block that is needed most, -1 = none */
	for (int how = 2; how; how--) if (how == 2 ? f->urgent : f->waiting) for (int i = 0; i < BLOCKS; i++) if (f->want[i] == how) return i;
	return -1;
}

static void set_want(net_film *f, int i, int how) { /* locked */
	f->urgent += (how == 2) - (f->want[i] == 2);
	f->waiting += (how == 1) - (f->want[i] == 1);
	f->want[i] = (uint8_t)how;
}

/* Each of the two connections of a film takes the next piece. The servers are far away and give one connection a small and very uneven part of
 * their speed (15 to 240 KB/s for the same film); two are about twice as fast, and the faster one takes more pieces. */
static void *load(void *o) {
	net_film *f = o;
	pthread_mutex_lock(&f->lock);
	const int me = f->ready ? 0 : 1;
	line *c = f->ready;
	int bad = 0, open = c != NULL;                  /* open: the first connection, it just goes on and on */
	int64_t reads = 0;                              /* the byte that comes next on it */
	f->ready = NULL;
	if (!c) c = calloc(1, sizeof *c);
	if (c && !open) c->fd = -1;
	char *buf = malloc(32768);
	pthread_cond_broadcast(&f->wake);
	while (c && buf && !f->stop) {
		f->w[me].cut = 0;
		if (f->broken) { pthread_cond_wait(&f->wake, &f->lock); continue; }
		const int b = wanted(f);                    /* a block of the head goes first */
		if (b >= 0) {
			if (open) { hang_up(c); open = 0; }
			set_want(f, b, 3);
			pthread_mutex_unlock(&f->lock);
			const int64_t from = (int64_t)b * BLOCK, to = from + BLOCK < f->size ? from + BLOCK : f->size;
			uint8_t *d = malloc(BLOCK);
			const int again = c->keep;
			int had = 0, e = !d ? -3 : ask(c, f->url, from, to, wall() + 25, &f->stop);
			if (e && d && again) { hang_up(c); e = ask(c, f->url, from, to, wall() + 25, &f->stop); }
			if (!e && c->status != 206) e = -3;
			while (!e && had < to - from) {
				const int n = body(c, (char *)d + had, (int)(to - from) - had, wall() + 15, &f->stop);
				if (n <= 0) e = -1; else had += n;
			}
			pthread_mutex_lock(&f->lock);
			if (e) free(d); else { f->block[b] = d; bad = 0; }
			set_want(f, b, e ? 2 : 0);
			pthread_cond_broadcast(&f->wake);
			if (!e) continue;
			goto lost;
		}
		if (f->w[me].got >= f->w[me].end) {
			if (f->next >= f->size || f->next >= room_until(f)) { pthread_cond_wait(&f->wake, &f->lock); continue; }
			f->w[me].got = f->next;
			f->next += f->next < 512 << 10 ? SMALL : PIECE;
			if (f->next > f->size) f->next = f->size;
			f->w[me].end = f->next;
		}
		const int64_t at = f->w[me].got, end = f->w[me].end;
		pthread_mutex_unlock(&f->lock);
		int k = 0;
		if (!open || reads != at) {
			if (open) hang_up(c);
			open = 0;
			const int again = c->keep;
			k = ask(c, f->url, at, end, wall() + 25, &f->w[me].cut);
			if (k && again && !f->w[me].cut) { hang_up(c); k = ask(c, f->url, at, end, wall() + 25, &f->w[me].cut); }       /* it was closed in the meantime */
			if (!k && c->status != 206) k = -3;
		}
		pthread_mutex_lock(&f->lock);
		while (!k && !f->stop && !f->w[me].cut && f->w[me].got < end) {
			if ((me || open) && f->urgent) { hang_up(c); open = 0; break; }                      /* the piece goes on afterwards */
			const int64_t rest = end - f->w[me].got;
			pthread_mutex_unlock(&f->lock);
			int n = body(c, buf, rest < 32768 ? (int)rest : 32768, wall() + 15, &f->w[me].cut);
			pthread_mutex_lock(&f->lock);
			while (n > 0 && !f->stop && !f->w[me].cut && !f->urgent && !f->waiting && f->w[me].got + n > room_until(f)) pthread_cond_wait(&f->wake, &f->lock);
			if (n > 0 && !f->stop && !f->w[me].cut && f->w[me].got + n > room_until(f)) { hang_up(c); open = 0; break; }        /* full, and the reader may wait for a block of the head: that first */
			if (n <= 0 || f->stop || f->w[me].cut) { k = 1; break; }
			int p = (int)(f->w[me].got % ROOM), one = n < ROOM - p ? n : ROOM - p;
			memcpy(f->mem + p, buf, one);
			memcpy(f->mem, buf + one, n - one);
			reads = f->w[me].got += n;
			count_up(f);
			f->came += n;
			double now = wall();
			if (now - f->since > 5) { if (now - f->since < 12) f->rate = f->came / (now - f->since); f->since = now; f->came = 0; }
			bad = 0;
			pthread_cond_broadcast(&f->wake);
		}
		if (!k && !f->w[me].cut) continue;
lost:
		hang_up(c);
		open = 0;
		if (f->stop || f->w[me].cut) continue;
		f->drops++;                                 /* lost: try again, a little later each time */
		if (++bad > 5) { f->broken = 1; bad = 0; pthread_cond_broadcast(&f->wake); continue; }
		pthread_mutex_unlock(&f->lock);
		for (int i = 0; i < bad * 4 && !f->w[me].cut && !f->stop; i++) usleep(250000);
		pthread_mutex_lock(&f->lock);
	}
	if (c) hang_up(c);
	free(c); free(buf);
	f->threads--;
	f->broken = 1;
	pthread_cond_broadcast(&f->wake);
	drop(f);
	return NULL;
}

net_film *net_open(const char *url, int *status) {
	line *c = calloc(1, sizeof *c);
	net_film *f = NULL;
	int s = c ? ask(c, url, -1, 0, wall() + 25, NULL) : -3;             /* as any player asks; this connection goes on loading */
	if (!s && c->status == 200 && c->total <= 0) { hang_up(c); s = ask(c, url, 0, 0, wall() + 25, NULL); }       /* it does not say how long the film is */
	if (!s) s = c->status;
	int64_t size = s == 206 || s == 200 ? c->total : 0;
	if (size > 0 && (f = calloc(1, sizeof *f)) && (f->mem = malloc(ROOM))) {      /* the system gives the memory only as it is filled */
		pthread_mutex_init(&f->lock, NULL);
		pthread_cond_init(&f->wake, NULL);
		snprintf(f->url, sizeof f->url, "%s", url);
		f->size = size;
		f->refs = 2;
		f->threads = 1;
		f->since = wall();
		f->ready = c;
		if (pthread_create(&f->thread, NULL, load, f)) { free(f->mem); free(f); f = NULL; }
		else {
			c = NULL;
			pthread_detach(f->thread);
			pthread_mutex_lock(&f->lock);
			while (f->ready) pthread_cond_wait(&f->wake, &f->lock);           /* the first one has taken it */
			f->refs++; f->threads++;
			if (pthread_create(&f->thread, NULL, load, f)) { f->refs--; f->threads--; }                   /* one does it too */
			else pthread_detach(f->thread);
			pthread_mutex_unlock(&f->lock);
		}
	} else if (f) { free(f); f = NULL; }
	if (c) hang_up(c);
	free(c);
	if (!f && s >= 200 && s < 300) s = -3;
	if (status) *status = s;
	return f;
}

/* After a jump the sound may begin far behind the key picture in the file. If the other reader is being served a little before AT, AT is on its way:
 * without this the two would send the loading back and forth for ever. */
static int on_its_way(net_film *f, const reader *me, int64_t at) {            /* locked */
	for (int i = 0; i < READERS; i++) {
		const reader *r = &f->r[i];
		if (r != me && r->used && !r->stop && r->at >= f->from && r->at <= f->to + NEAR && at >= r->at && at - r->at < 4 << 20) return 1;
	}
	return 0;
}

static int r_read(void *o, int64_t at, uint8_t *to, int n) {
	reader *r = o;
	net_film *f = r->f;
	pthread_mutex_lock(&f->lock);
	r->at = at;
	pthread_cond_broadcast(&f->wake);               /* there may be room again */
	while (!r->stop && at < f->size && (at < f->from || at >= f->to)) {
		if (at < f->from || (at > f->to + NEAR + (f->to ? 0 : SMALL) && !on_its_way(f, r, at))) begin_at(f, at > 65536 ? at - 65536 : 0);             /* a jump; the other reader is close by */
		else if (f->broken) break;
		pthread_cond_wait(&f->wake, &f->lock);
	}
	int got = r->stop ? -1 : at >= f->size ? 0 : at < f->from || at >= f->to ? -1 : 0;
	if (!got && at < f->size) {
		got = n < f->to - at ? n : (int)(f->to - at);
		int p = (int)(at % ROOM), one = got < ROOM - p ? got : ROOM - p;
		memcpy(to, f->mem + p, one);
		memcpy(to + one, f->mem, got - one);
		r->at = at + got;
	}
	pthread_mutex_unlock(&f->lock);
	return got;
}

static int r_part(void *o, int64_t at, uint8_t *to, int n) {                  /* index_part */
	reader *r = o;
	net_film *f = r->f;
	int good = at >= 0 && at + n <= f->size && at + n <= (int64_t)BLOCKS * BLOCK;
	pthread_mutex_lock(&f->lock);
	if (good && !n && !to) {                        /* the film's head is taken in blocks from now on; what has come of it is kept as such */
		while (!r->stop && !f->broken && f->from == 0 && f->to < BLOCK && f->size > BLOCK) pthread_cond_wait(&f->wake, &f->lock);
		for (int b = 0; !f->from && (b + 1) * BLOCK <= f->to && (b + 1) * BLOCK <= ROOM; b++)
			if (!f->block[b] && (f->block[b] = malloc(BLOCK))) memcpy(f->block[b], f->mem + b * BLOCK, BLOCK);
		if (at < f->from || at > f->to) begin_at(f, at);
	}
	while (good && n > 0) {
		const int b = (int)(at / BLOCK), in = (int)(at % BLOCK);
		int64_t k = BLOCK - in < n ? BLOCK - in : n;
		if (f->block[b]) { if (to) memcpy(to, f->block[b] + in, k); }
		else if (!to) { if (!f->want[b]) { set_want(f, b, 1); pthread_cond_broadcast(&f->wake); } }
		else if (at >= f->from && at < f->to) {     /* it came with the beginning */
			const int p = (int)(at % ROOM);
			if (k > f->to - at) k = f->to - at;
			if (k > ROOM - p) k = ROOM - p;
			memcpy(to, f->mem + p, k);
		} else {
			if (r->stop || f->broken) { good = 0; break; }
			if (f->want[b] < 2) { set_want(f, b, 2); pthread_cond_broadcast(&f->wake); }
			pthread_cond_wait(&f->wake, &f->lock);
			continue;
		}
		at += k; n -= (int)k;
		if (to) to += k;
	}
	pthread_mutex_unlock(&f->lock);
	return good;
}

static void r_stop(void *o) {
	reader *r = o;
	pthread_mutex_lock(&r->f->lock);
	r->stop = 1;
	pthread_cond_broadcast(&r->f->wake);
	pthread_mutex_unlock(&r->f->lock);
}

static void r_release(void *o) {
	reader *r = o;
	pthread_mutex_lock(&r->f->lock);
	r->stop = 1;
	r->used = 0;
	drop(r->f);
}

static int r_enough(void *o) {                      /* enough in hand to play on */
	reader *r = o;
	net_film *f = r->f;
	pthread_mutex_lock(&f->lock);
	int e = f->broken || f->to >= f->size || (r->at >= f->from && f->to - r->at >= r->need) || f->to >= room_until(f);
	pthread_mutex_unlock(&f->lock);
	return e;
}

tube_source net_source(net_film *f, int need) {
	tube_source s = { 0 };
	pthread_mutex_lock(&f->lock);
	for (int i = 0; i < READERS && !s.read; i++) if (!f->r[i].used) {
		f->r[i] = (reader){ f, 0, 0, 1, 0, need };
		f->refs++;
		s = (tube_source){ r_read, r_stop, r_release, f->size, &f->r[i], r_enough, r_part };
	}
	pthread_mutex_unlock(&f->lock);
	return s;
}

void net_look(net_film *f, net_state *s) {
	pthread_mutex_lock(&f->lock);
	*s = (net_state){ f->size, f->from, f->to, f->rate, f->to >= room_until(f), f->broken, f->drops };
	pthread_mutex_unlock(&f->lock);
}

void net_stop(net_film *f) {
	pthread_mutex_lock(&f->lock);
	for (int i = 0; i < READERS; i++) f->r[i].stop = 1;
	pthread_cond_broadcast(&f->wake);
	pthread_mutex_unlock(&f->lock);
}

void net_release(net_film *f) { pthread_mutex_lock(&f->lock); drop(f); }

/* ---- the lists ---- */
static int put(char *to, int at, int room, unsigned u) {                      /* one character as UTF-8 */
	int n = u < 0x80 ? 1 : u < 0x800 ? 2 : u < 0x10000 ? 3 : 4;
	if (at + n >= room) return -1;
	if (n == 1) to[at] = (char)u;
	else for (int i = n - 1; i >= 0; i--, u >>= 6) to[at + i] = (char)(i ? 0x80 | (u & 63) : (0xF00 >> n) | u);
	return at + n;
}

static void plain(char *to, int room, const char *a, const char *b) {         /* text with &amp; and the like, cut at a whole character */
	static const struct { const char *name; char c; } names[] = { { "amp;", '&' }, { "lt;", '<' }, { "gt;", '>' }, { "quot;", '"' }, { "apos;", '\'' } };
	int n = 0;
	while (a < b && (*a == ' ' || *a == '\n' || *a == '\r' || *a == '\t')) a++;
	while (a < b) {
		if (*a == '&') {
			unsigned u = 0;
			const char *e = a + 1;
			if (*e == '#') {
				char *q;
				u = (unsigned)(e[1] == 'x' ? strtoul(e + 2, &q, 16) : strtoul(e + 1, &q, 10));
				e = *q == ';' ? q + 1 : a;
				if (u > 0x10FFFF || (u >= 0xD800 && u < 0xE000)) u = '?';
			} else for (int i = 0; i < 5; i++) if (!strncmp(e, names[i].name, strlen(names[i].name))) { u = (unsigned char)names[i].c; e += strlen(names[i].name); break; }
			if (u && e > a) { int k = put(to, n, room, u); if (k < 0) break; n = k; a = e; continue; }
		}
		int k = (*a & 0x80) == 0 ? 1 : (*a & 0xE0) == 0xC0 ? 2 : (*a & 0xF0) == 0xE0 ? 3 : 4;
		if (n + k >= room || a + k > b) break;
		while (k--) to[n++] = *a++;
	}
	while (n && (to[n - 1] == ' ' || to[n - 1] == '\n')) n--;
	to[n] = 0;
}

static const char *find(const char *a, const char *b, const char *what) {
	const char *p = strstr(a, what);
	return p && p < b ? p + strlen(what) : NULL;
}

static void inside(char *to, int room, const char *a, const char *b, const char *tag) {        /* <tag ...>text< */
	to[0] = 0;
	const char *p = find(a, b, tag);
	if (!p || !(p = strchr(p, '>')) || p >= b) return;
	const char *e = strchr(++p, '<');
	if (e && e <= b) plain(to, room, p, e);
}

int net_entries(const char *xml, net_entry *to, int max, int comments) {
	int n = 0;
	const char *p = xml;
	while (n < max && (p = strstr(p, "<entry"))) {
		const char *e = strstr(p, "</entry>");
		if (!e) break;
		net_entry *v = &to[n];
		memset(v, 0, sizeof *v);
		v->views = -1;
		inside(v->id, sizeof v->id, p, e, "<yt:videoid");
		inside(v->title, sizeof v->title, p, e, "<title");
		inside(v->who, sizeof v->who, p, e, "<name");
		char full[sizeof v->who];                    /* the other one is in %E7%88 for names that are not Latin */
		inside(full, sizeof full, p, e, "<yt9full");
		if (full[0]) memcpy(v->who, full, sizeof full);
		inside(v->about, sizeof v->about, p, e, "<content");
		inside(v->day, sizeof v->day, p, e, "<published");
		inside(v->owner, sizeof v->owner, p, e, "<yt:userId");
		const char *q = find(p, e, "<yt:duration seconds=");
		if (q) v->length = atof(q + 1);
		if ((q = find(p, e, "viewCount=")) && q[1] >= '0' && q[1] <= '9') v->views = atoll(q + 1);        /* some lists have words there */
		p = e;
		if (comments) { n += v->about[0] != 0; continue; }
		if (strlen(v->id) == 11 && strspn(v->id, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == 11 && v->title[0]) n++;
	}
	return n;
}
