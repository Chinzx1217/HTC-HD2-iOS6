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
enum { ROOM = 12 << 20, BACK = 512 << 10, NEAR = 128 << 10, READERS = 2, HEAD = 8192 };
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
	int first;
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

/* 0 or < 0 as net_get */
static int ask(line *c, const char *url, int64_t from, double until, volatile int *stop) {
	char host[256], port[8] = "80", text[1200];
	memset(c, 0, sizeof *c);
	c->fd = -1;
	if (strncmp(url, "http://", 7)) return -3;
	const char *h = url + 7, *path = h + strcspn(h, "/?");
	size_t n = path - h;
	if (!n || n >= sizeof host || strlen(url) > 580) return -3;
	memcpy(host, h, n); host[n] = 0;
	char where[256];
	strcpy(where, host);
	char *colon = strchr(host, ':');
	if (colon) { *colon = 0; snprintf(port, sizeof port, "%s", colon + 1); }
	c->fd = dial(host, port, until, stop);
	if (c->fd < 0) return -1;
	int k = snprintf(text, sizeof text, "GET %s%s HTTP/1.1\r\nHost: %s\r\nUser-Agent: " AGENT "\r\nAccept: */*\r\nConnection: close\r\n", *path == '/' ? "" : "/", path, where);
	if (from >= 0) k += snprintf(text + k, sizeof text - k, "Range: bytes=%lld-\r\n", (long long)from);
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

static void hang_up(line *c) { if (c->fd >= 0) close(c->fd); c->fd = -1; }

int net_get(const char *url, int seconds, int max, char **data, int *bytes, char *where, int head_only) {
	double until = wall() + seconds;
	char now[600];
	line *c = malloc(sizeof *c);
	int r = -3;
	if (data) *data = NULL;
	if (bytes) *bytes = 0;
	if (!c) return -3;
	snprintf(now, sizeof now, "%s", url);
	for (int hop = 0; hop < 5; hop++) {
		r = ask(c, now, -1, until, NULL);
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
	uint8_t *mem;                                   /* a ring: byte N of the file is at N % ROOM */
	int64_t size, from, to, jump;                   /* jump >= 0: begin again there */
	int refs, broken, drops;
	volatile int stop, cut;                         /* cut: leave this connection */
	double rate, since;
	int64_t came;
	reader r[READERS];
};

static void drop(net_film *f) {                     /* locked; unlocks */
	int left = --f->refs;
	if (left == 1) { f->stop = 1; pthread_cond_broadcast(&f->wake); }         /* only the thread still holds it */
	pthread_mutex_unlock(&f->lock);
	if (left) return;
	pthread_mutex_destroy(&f->lock);
	pthread_cond_destroy(&f->wake);
	free(f->mem);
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

static void *load(void *o) {
	net_film *f = o;
	line *c = malloc(sizeof *c);
	char *buf = malloc(32768);
	int bad = 0;
	pthread_mutex_lock(&f->lock);
	while (c && buf && !f->stop) {
		if (f->jump >= 0) { f->from = f->to = f->jump; f->jump = -1; f->broken = 0; bad = 0; }
		f->cut = 0;
		if (f->broken || f->to >= room_until(f)) { pthread_cond_wait(&f->wake, &f->lock); continue; }
		int64_t at = f->to;
		pthread_mutex_unlock(&f->lock);
		int k = ask(c, f->url, at, wall() + 25, &f->cut);
		if (!k && c->status != 206 && !(c->status == 200 && !at)) k = -3;
		while (!k) {
			int n = body(c, buf, 32768, wall() + 15, &f->cut);
			pthread_mutex_lock(&f->lock);
			while (n > 0 && !f->stop && f->jump < 0 && f->to + n > room_until(f) && f->to + n <= f->size) pthread_cond_wait(&f->wake, &f->lock);
			if (n <= 0 || f->stop || f->jump >= 0) k = 1;
			else {
				if (f->to + n > f->size) n = (int)(f->size - f->to);
				int p = (int)(f->to % ROOM), one = n < ROOM - p ? n : ROOM - p;
				memcpy(f->mem + p, buf, one);
				memcpy(f->mem, buf + one, n - one);
				f->to += n;
				if (f->to - f->from > ROOM) f->from = f->to - ROOM;
				f->came += n;
				double now = wall();
				if (now - f->since > 5) { if (now - f->since < 12) f->rate = f->came / (now - f->since); f->since = now; f->came = 0; }
				bad = 0;
				if (f->to >= f->size) k = 1;
				pthread_cond_broadcast(&f->wake);
			}
			pthread_mutex_unlock(&f->lock);
		}
		hang_up(c);
		pthread_mutex_lock(&f->lock);
		if (f->stop || f->jump >= 0 || f->to >= f->size) continue;
		f->drops++;                                 /* lost: try again, a little later each time */
		if (++bad > 5) { f->broken = 1; pthread_cond_broadcast(&f->wake); continue; }
		pthread_mutex_unlock(&f->lock);
		for (int i = 0; i < bad * 4 && !f->cut && !f->stop; i++) usleep(250000);
		pthread_mutex_lock(&f->lock);
	}
	free(c); free(buf);
	f->broken = 1;
	pthread_cond_broadcast(&f->wake);
	drop(f);
	return NULL;
}

net_film *net_open(const char *url, int *status) {
	line *c = malloc(sizeof *c);
	net_film *f = NULL;
	int s = c ? ask(c, url, 0, wall() + 25, NULL) : -3;
	if (!s) s = c->status;
	int64_t size = s == 206 || s == 200 ? c->total : 0;
	if (c) hang_up(c);
	free(c);
	if (size > 0 && (f = calloc(1, sizeof *f)) && (f->mem = malloc(ROOM))) {      /* the system gives the memory only as it is filled */
		pthread_mutex_init(&f->lock, NULL);
		pthread_cond_init(&f->wake, NULL);
		snprintf(f->url, sizeof f->url, "%s", url);
		f->size = size;
		f->jump = -1;
		f->refs = 2;
		f->since = wall();
		if (pthread_create(&f->thread, NULL, load, f)) { free(f->mem); free(f); f = NULL; }
		else pthread_detach(f->thread);
	} else if (f) { free(f); f = NULL; }
	if (!f && s >= 200 && s < 300) s = -3;
	if (status) *status = s;
	return f;
}

static int r_read(void *o, int64_t at, uint8_t *to, int n) {
	reader *r = o;
	net_film *f = r->f;
	pthread_mutex_lock(&f->lock);
	r->at = at;
	pthread_cond_broadcast(&f->wake);               /* there may be room again */
	while (!r->stop && at < f->size && (at < f->from || at >= f->to)) {
		if (f->jump < 0 && (at < f->from || at > f->to + NEAR)) {              /* a jump; the other reader is close by */
			f->jump = at > 65536 ? at - 65536 : 0;
			f->cut = 1;
			pthread_cond_broadcast(&f->wake);
		} else if (f->broken && f->jump < 0) break;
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
		s = (tube_source){ r_read, r_stop, r_release, f->size, &f->r[i], r_enough };
	}
	pthread_mutex_unlock(&f->lock);
	return s;
}

void net_look(net_film *f, net_state *s) {
	pthread_mutex_lock(&f->lock);
	*s = (net_state){ f->size, f->from, f->to, f->rate, f->to >= room_until(f), f->broken, f->drops };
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
