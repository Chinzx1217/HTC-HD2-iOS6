/* http.c: see http.h */
#include "http.h"
#include "core.h"
#include "tls.h"
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
enum { HEAD = 8192, NAME = 200, URL = 2200, HOPS = 4, CONNECT_S = 12, STALE_S = 50 };

struct http_line {
	int fd, secure, used;                                   /* used: it has answered before, so it may have been closed meanwhile */
	tls *t;
	char host[NAME], port[8], agent[120];
	char head[HEAD];
	double last;                                            /* when it was used; after a pause of the app the other side is long gone */
	int have, at;                                           /* bytes behind the head that came with it */
};

double wall(void) {
	struct timeval t;
	gettimeofday(&t, NULL);
	return t.tv_sec + t.tv_usec * 1e-6;
}

int wait_fd(int fd, int out, double until, volatile int *stop) {
	for (;;) {
		if (stop && *stop) return TLS_BROKEN;
		struct pollfd p = { fd, out ? POLLOUT : POLLIN, 0 };
		int r = poll(&p, 1, 250);
		if (r > 0) return 0;
		if (r < 0 && errno != EINTR) return TLS_BROKEN;
		if (wall() > until) return TLS_LATE;
	}
}

static int get(http_line *l, char *to, int n, double until, volatile int *stop) {
	if (l->t) return tls_read(l->t, to, n, until, stop);
	for (;;) {
		int r = (int)recv(l->fd, to, n, 0);
		if (r >= 0) return r;
		if (errno != EAGAIN && errno != EINTR) return TLS_BROKEN;
		if ((r = wait_fd(l->fd, 0, until, stop))) return r;
	}
}

static int put(http_line *l, const char *from, int n, double until, volatile int *stop) {
	if (l->t) return tls_write(l->t, from, n, until, stop);
	while (n > 0) {
		int r = (int)send(l->fd, from, n, MSG_NOSIGNAL);
		if (r > 0) { from += r; n -= r; continue; }
		if (r < 0 && errno != EAGAIN && errno != EINTR) return TLS_BROKEN;
		if ((r = wait_fd(l->fd, 1, until, stop))) return r;
	}
	return 0;
}

static void hang_up(http_line *l) {
	if (l->t) tls_close(l->t);
	if (l->fd >= 0) close(l->fd);
	l->t = NULL;
	l->fd = -1;
	l->used = l->have = l->at = 0;
}

static int dial(http_line *l, double until, volatile int *stop) {
	struct addrinfo want, *all = NULL;
	memset(&want, 0, sizeof want);
	want.ai_socktype = SOCK_STREAM;
	want.ai_family = AF_INET;
	if (l->secure && !tls_here()) return TLS_MISSING;
	if (getaddrinfo(l->host, l->port, &want, &all)) return TLS_BROKEN;
	int why = TLS_BROKEN;
	double end = wall() + CONNECT_S < until ? wall() + CONNECT_S : until;
	for (struct addrinfo *a = all; a && l->fd < 0; a = a->ai_next) {
		int fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol), one = 1;
		if (fd < 0) continue;
#ifdef SO_NOSIGPIPE
		setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
		setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
		fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
		int good = !connect(fd, a->ai_addr, a->ai_addrlen);
		if (!good && errno == EINPROGRESS) {
			int e = 1;
			socklen_t k = sizeof e;
			why = wait_fd(fd, 1, end, stop);
			good = !why && !getsockopt(fd, SOL_SOCKET, SO_ERROR, &e, &k) && !e;
			if (!why) why = TLS_BROKEN;
		}
		if (good) l->fd = fd; else close(fd);
	}
	freeaddrinfo(all);
	if (l->fd < 0) return why;
	if (l->secure && !(l->t = tls_open(l->fd, l->host, end, stop, &why))) { hang_up(l); return why; }
	return 0;
}

/* The parts of a URL. 0 = not one of ours. */
static int parts(const char *url, int *secure, char *host, char *port, const char **path) {
	const char *h;
	if (!strncmp(url, "https://", 8)) { *secure = 1; h = url + 8; }
	else if (!strncmp(url, "http://", 7)) { *secure = 0; h = url + 7; }
	else return 0;
	size_t n = strcspn(h, "/?#");
	*path = h + n;
	if (!n || n >= NAME || memchr(h, '@', n)) return 0;
	for (const char *p = url; *p; p++) if ((unsigned char)*p <= ' ' || (unsigned char)*p >= 127) return 0;       /* no way to slip in a line */
	memcpy(host, h, n);
	host[n] = 0;
	strcpy(port, *secure ? "443" : "80");
	char *c = strchr(host, ':');
	if (c) {
		*c = 0;
		if (!c[1] || strlen(c + 1) > 5 || strspn(c + 1, "0123456789") != strlen(c + 1)) return 0;
		strcpy(port, c + 1);
	}
	return 1;
}

static int raw(http_line *l, char *to, int n, double until, volatile int *stop) {
	if (l->at < l->have) {
		if (n > l->have - l->at) n = l->have - l->at;
		memcpy(to, l->head + l->at, (size_t)n);
		l->at += n;
		return n;
	}
	return get(l, to, n, until, stop);
}

/* a line without its end; length or < 0 */
static int text_line(http_line *l, char *to, int room, double until, volatile int *stop) {
	int n = 0, r;
	while ((r = raw(l, to + n, 1, until, stop)) == 1) {
		if (to[n] == '\n') { if (n && to[n - 1] == '\r') n--; to[n] = 0; return n; }
		if (++n >= room) return -3;
	}
	return r ? r : TLS_BROKEN;
}

/* N < 0: until the server closes. Adds to the answer. 0 or < 0. */
static int load(http_line *l, http_answer *a, int *room, int64_t n, int most, double until, volatile int *stop) {
	while (n) {
		if (a->bytes + 1 >= *room) {
			int more = *room ? *room * 2 : 16384;
			if (n > 0 && a->bytes + n + 1 > more && n < most) more = a->bytes + (int)n + 1;
			if (more > most + 1) more = most + 1;
			if (more <= a->bytes + 1) return -3;            /* longer than anything we asked for */
			char *d = realloc(a->data, (size_t)more);
			if (!d) return -3;
			a->data = d;
			*room = more;
		}
		int k = *room - 1 - a->bytes;
		if (n > 0 && k > n) k = (int)n;
		k = raw(l, a->data + a->bytes, k, until, stop);
		if (k < 0) return k;
		if (!k) return n < 0 ? 0 : TLS_BROKEN;
		a->bytes += k;
		if (n > 0) n -= k;
	}
	return 0;
}

static void forget(http_answer *a) { free(a->data); memset(a, 0, sizeof *a); }

/* One question on the open connection. GOAL gets the address of a redirect. *KEEP: the connection can be used again. *CLEAN: it broke before a single byte came. */
static int ask(http_line *l, const char *path, const char *etag, long fresh_default, int most, double until, volatile int *stop, http_answer *a, char *goal, int *keep, int *clean) {
	char q[URL + 700], s[400], where[NAME + 8];
	int usual = !strcmp(l->port, l->secure ? "443" : "80");
	snprintf(where, sizeof where, usual ? "%s" : "%s:%s", l->host, l->port);
	int n = snprintf(q, sizeof q, "GET %s%s HTTP/1.1\r\nHost: %s\r\nUser-Agent: %s\r\nAccept: */*\r\nConnection: keep-alive\r\n", *path == '/' ? "" : "/", path, where, l->agent);
	if (n > 0 && n < (int)sizeof q && etag && *etag) n += snprintf(q + n, sizeof q - n, "If-None-Match: %s\r\n", etag);
	if (n < 0 || n + 3 > (int)sizeof q) return -3;
	strcpy(q + n, "\r\n");
	*keep = 0;
	*clean = 1;
	l->have = l->at = 0;
	int r = put(l, q, n + 2, until, stop);
	if (r) return r;
	char *end = NULL;
	while (!end) {
		if (l->have >= HEAD - 1) return -3;
		r = get(l, l->head + l->have, HEAD - 1 - l->have, until, stop);
		if (r <= 0) return r ? r : TLS_BROKEN;
		*clean = 0;
		l->have += r;
		l->head[l->have] = 0;
		end = strstr(l->head, "\r\n\r\n");
	}
	l->at = (int)(end + 4 - l->head);
	int minor = 0, status = 0, length = -1, chunked = 0, room = 0;
	char hold = end[2];
	end[2] = 0;                                             /* the head ends here for head_field */
	if (sscanf(l->head, "HTTP/1.%d %d", &minor, &status) != 2 || status < 200 || status > 599) return -3;
	if (head_field(l->head, "Content-Length", s, sizeof s)) {
		if (strspn(s, "0123456789") != strlen(s) || strlen(s) > 9) return -3;
		length = atoi(s);
	}
	if (head_field(l->head, "Transfer-Encoding", s, sizeof s)) { if (strcasecmp(s, "chunked")) return -3; chunked = 1; }
	int open = minor >= 1;
	if (head_field(l->head, "Connection", s, sizeof s)) { if (!strcasecmp(s, "close")) open = 0; else if (!strcasecmp(s, "keep-alive")) open = 1; }
	a->fresh = fresh_for(l->head, fresh_default);
	if (!head_field(l->head, "ETag", a->etag, sizeof a->etag)) a->etag[0] = 0;
	goal[0] = 0;
	if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)
		if (!head_field(l->head, "Location", goal, URL)) return -3;
	end[2] = hold;
	if (status == 204 || status == 304) length = chunked = 0;
	if (chunked) {
		for (;;) {
			if ((r = text_line(l, s, sizeof s, until, stop)) < 0) return r;
			char *stops;
			long k = strtol(s, &stops, 16);
			if (stops == s || k < 0 || k > most) return -3;
			if (!k) break;
			if ((r = load(l, a, &room, k, most, until, stop))) return r;
			if ((r = text_line(l, s, sizeof s, until, stop))) return r < 0 ? r : -3;
		}
		while ((r = text_line(l, s, sizeof s, until, stop)) > 0) {}
		if (r < 0) return r;
	} else {
		if (length > most) return -3;
		if ((r = load(l, a, &room, length, most, until, stop))) return r;
		if (length < 0) open = 0;
	}
	if (a->data) a->data[a->bytes] = 0;
	*keep = open && l->at == l->have;
	return status;
}

http_line *http_new(const char *agent) {
	http_line *l = calloc(1, sizeof *l);
	if (!l) return NULL;
	l->fd = -1;
	snprintf(l->agent, sizeof l->agent, "%s", agent);
	return l;
}

void http_free(http_line *l) {
	if (!l) return;
	hang_up(l);
	free(l);
}

int http_get(http_line *l, const char *url, const char *etag, long fresh_default, int seconds, int most, volatile int *stop, http_answer *a) {
	double until = wall() + seconds;
	char now[URL], goal[URL], host[NAME], port[8];
	const char *path;
	int secure, r = -3, was_secure = 0;
	memset(a, 0, sizeof *a);
	if (strlen(url) >= sizeof now) return a->status = -3;
	strcpy(now, url);
	for (int hop = 0; hop <= HOPS; hop++) {
		r = -3;
		if (!parts(now, &secure, host, port, &path) || (was_secure && !secure)) break;       /* never from https back to http */
		was_secure = secure;
		if (l->fd >= 0 && (l->secure != secure || strcmp(l->host, host) || strcmp(l->port, port))) hang_up(l);
		if (l->fd >= 0 && (wall() - l->last > STALE_S || wall() < l->last)) hang_up(l);
		strcpy(l->host, host);
		strcpy(l->port, port);
		l->secure = secure;
		for (int try = 0; try < 2; try++) {
			int old = l->fd >= 0 && l->used, keep = 0, clean = 0;
			forget(a);
			if (l->fd < 0 && (r = dial(l, until, stop))) break;
			r = ask(l, path, etag, fresh_default, most, until, stop, a, goal, &keep, &clean);
			if (r < 0 || !keep) hang_up(l); else { l->used = 1; l->last = wall(); }
			if (!(old && clean && r == TLS_BROKEN && !(stop && *stop))) break;       /* the server had closed the kept connection: once more */
		}
		if (r < 0 || !goal[0]) break;
		if (goal[0] == '/') {
			char full[URL];
			int n = snprintf(full, sizeof full, "%s://%s:%s%s", secure ? "https" : "http", host, port, goal);
			if (n < 0 || n >= (int)sizeof full) { r = -3; break; }
			strcpy(now, full);
		} else strcpy(now, goal);
		r = -3;                                             /* what is said if there are too many */
	}
	if (r < 0) forget(a);
	return a->status = r;
}
