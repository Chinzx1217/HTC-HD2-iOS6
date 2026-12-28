/* leo-weather for launchd: launchproxy starts it once for every connection to 127.0.0.1:8021, the connection is stdin.
 * One question, one answer, end. Nothing stays in memory between two updates of the weather. */
#include "core.h"
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>

#ifndef LEO_CITIES
#define LEO_CITIES "/usr/local/libexec/leo-weather-cities.bin"
#endif
/* the app gives up after 60 s. Wi-Fi that is just coming up gets this long before the app is told that there is no network. */
enum { ALL = 50, WAIT_FOR_NET = 20, STEP = 15, MOST = 1 << 20 };

static time_t start;
static struct link { int fd; char host[64]; } net = { -1, "" };

static int failed, why;                 /* why = what the last try to connect ended with; 0 = no answer in time */
static const char *stage = "";

void leo_note(const char *what, const char *host, int number)
{
	failed = 1;
#ifdef LEO_TEST_PORT
	fprintf(stderr, "leo-weather: %s %s %d\n", what, host, number);
#else
	syslog(LOG_NOTICE, "leo-weather: %s %s %d", what, host, number);
#endif
}

static void hang_up(void)
{
	if (net.fd >= 0) close(net.fd);
	net.fd = -1;
}

static int ready(int fd, short what, int seconds)
{
	struct pollfd p = { fd, what, 0 };
	int r;
	do r = poll(&p, 1, seconds * 1000); while (r < 0 && errno == EINTR);
	return r > 0;
}

static int dial(const char *host)
{
	struct addrinfo hints, *list, *a;
	int fd = -1;
	memset(&hints, 0, sizeof hints);
	hints.ai_socktype = SOCK_STREAM;
	stage = "no address";
#ifdef LEO_TEST_PORT
	(void)host;
	if ((why = getaddrinfo("127.0.0.1", getenv("LEO_TEST_PORT"), &hints, &list))) return -1;
#else
	if ((why = getaddrinfo(host, "80", &hints, &list))) return -1;
#endif
	stage = "no connection";
	for (a = list; a && fd < 0; a = a->ai_next) {
		int error = 0;
		socklen_t n = sizeof error;
		if ((fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol)) < 0) { why = errno; continue; }
		fcntl(fd, F_SETFL, O_NONBLOCK);
		if (connect(fd, a->ai_addr, a->ai_addrlen) && (errno != EINPROGRESS || !ready(fd, POLLOUT, STEP) ||
		    getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &n) || error)) {
			why = error ? error : errno == EINPROGRESS ? 0 : errno;
			close(fd);
			fd = -1;
		}
	}
	freeaddrinfo(list);
	return fd;
}

static int put(int fd, const char *s, size_t n)
{
	while (n) {
		ssize_t k = write(fd, s, n);
		if (k > 0) { s += k; n -= (size_t)k; }
		else if (k < 0 && errno == EINTR) continue;
		else if (k < 0 && errno == EAGAIN && ready(fd, POLLOUT, STEP)) continue;
		else return 0;
	}
	return 1;
}

/* more bytes behind t; 1 = some, 0 = end, -1 = broken */
static int more(int fd, struct text *t)
{
	char b[4096];
	for (;;) {
		ssize_t k = read(fd, b, sizeof b);
		if (k > 0) { text_add(t, b, (size_t)k); return t->bad || t->n > MOST ? -1 : 1; }
		if (!k) return 0;
		if (errno == EINTR) continue;
		if (errno != EAGAIN || !ready(fd, POLLIN, STEP)) return -1;
	}
}

static const char *header(const char *head, const char *name)
{
	size_t n = strlen(name);
	for (const char *p = strstr(head, "\r\n"); p && p[2] != '\r'; p = strstr(p + 2, "\r\n"))
		if (!strncasecmp(p + 2, name, n) && p[2 + n] == ':') return p + 3 + n + strspn(p + 3 + n, " ");
	return NULL;
}

/* one answer; status, 0 = nothing came (the connection may have been closed since the last one) */
static int answer(struct text *t, char **body, size_t *length)
{
	const char *p, *end;
	int r, status;
	while (!t->p || !(end = strstr(t->p, "\r\n\r\n"))) if (more(net.fd, t) < 1) return 0;
	size_t at = (size_t)(end + 4 - t->p);
	t->p[at - 2] = '\r';
	if (sscanf(t->p, "HTTP/1.%*d %d", &status) != 1) return 0;
	if (status < 100 || status > 599) return 0;
	struct text out = { 0 };
	int keep = !((p = header(t->p, "Connection")) && !strncasecmp(p, "close", 5));
	if ((p = header(t->p, "Transfer-Encoding")) && !strncasecmp(p, "chunked", 7)) {
		for (;;) {
			char *stop;
			while (!strstr(t->p + at, "\r\n")) if (more(net.fd, t) < 1) goto broken;
			unsigned long n = strtoul(t->p + at, &stop, 16);
			if (stop == t->p + at || n > MOST) goto broken;
			at = (size_t)(strstr(t->p + at, "\r\n") + 2 - t->p);
			while (t->n < at + n + 2) if (more(net.fd, t) < 1) goto broken;
			if (memcmp(t->p + at + n, "\r\n", 2)) goto broken;
			if (!n) break;
			text_add(&out, t->p + at, n);
			at += n + 2;
		}
	} else if ((p = header(t->p, "Content-Length"))) {
		unsigned long n = strtoul(p, NULL, 10);
		if (n > MOST) goto broken;
		while (t->n < at + n) if (more(net.fd, t) < 1) goto broken;
		text_add(&out, t->p + at, n);
	} else {
		while ((r = more(net.fd, t)) > 0) { }
		if (r < 0) goto broken;
		text_add(&out, t->p + at, t->n - at);
		keep = 0;
	}
	if (!keep) hang_up();
	if (!out.p) text_str(&out, "");
	if (out.bad) goto broken;
	*body = out.p;
	*length = out.n;
	return status;
broken:
	text_free(&out);
	return 0;
}

#ifdef LEO_RECORDED                                           /* the emulator has no network: the same weather for every place */
#include "recorded.h"
static int recorded(const char *path, char **body, size_t *length)
{
	struct text t = { 0 };
	const char *p;
	if (!strncmp(path, "/v1/forecast", 12)) {
		int n = 1;
		for (p = strstr(path, "latitude=") + 9; *p && *p != '&'; p++) n += *p == ',';
		if (n > 1) text_str(&t, "[");
		for (int i = 0; i < n; i++) { if (i) text_str(&t, ","); text_str(&t, weather_answer); }
		if (n > 1) text_str(&t, "]");
	} else if (!strncmp(path, "/v1/search", 10)) text_str(&t, search_answer);
	else {
		unsigned long id = (p = strstr(path, "id=")) ? strtoul(p + 3, NULL, 10) : 0;
		for (size_t i = 0; i < sizeof name_answer / sizeof *name_answer; i++) if (name_answer[i].id == id) text_str(&t, name_answer[i].text);
		if (!t.p) return 404;
	}
	*body = t.p;
	*length = t.n;
	return 200;
}
#endif

static int fetch(void *context, const char *host, const char *path, char **body, size_t *length)
{
#ifdef LEO_RECORDED
	if (path) return recorded(path, body, length);
#endif
	(void)context;
	*body = NULL;
	*length = 0;
	for (int fresh = 0; fresh < 2; ) {
		if (net.fd < 0 || strcmp(net.host, host)) {
			hang_up();
			while ((net.fd = dial(host)) < 0) {
				if (time(NULL) - start >= WAIT_FOR_NET) { leo_note(stage, host, why); return 0; }
				sleep(2);
			}
			snprintf(net.host, sizeof net.host, "%s", host);
			fresh = 1;
		}
		struct text q = { 0 }, t = { 0 };
		text_str(&q, "GET ");
		text_str(&q, path);
		text_fmt(&q, " HTTP/1.1\r\nHost: %s\r\nUser-Agent: leo-weather/1.0\r\nAccept: application/json\r\n\r\n", host);
		int status = !q.bad && put(net.fd, q.p, q.n) ? answer(&t, body, length) : 0;
		text_free(&q);
		text_free(&t);
		if (status) {
			if (status != 200) leo_note("HTTP", host, status);
			return status;
		}
		hang_up();
		fresh++;                                      /* an old connection that was closed gets one new one, a new one none */
	}
	leo_note("no whole answer", host, 0);
	return 0;
}

int main(void)
{
	struct leo_weather w = { fetch, NULL, NULL, 0 };
	struct text q = { 0 }, out = { 0 }, head = { 0 };
	struct stat s;
	char *path, *end;
	int fd;

	start = time(NULL);
	alarm(ALL);
	signal(SIGPIPE, SIG_IGN);
	while (!q.p || !strstr(q.p, "\r\n\r\n")) if (q.n > 65536 || !ready(0, POLLIN, STEP) || more(0, &q) < 1) return 1;
	if (strncmp(q.p, "GET ", 4) || !(path = strchr(q.p, '?')) || !(end = strpbrk(path, " \r\n")) || *end != ' ') return 1;
	*end = 0;
	if ((fd = open(LEO_CITIES, O_RDONLY)) >= 0 && !fstat(fd, &s) && s.st_size > 0) {
		void *p = mmap(NULL, (size_t)s.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
		if (p != MAP_FAILED) { w.data = p; w.data_length = (size_t)s.st_size; }
	}
	if (!leo_weather_answer(&w, path + 1, &out)) return 1;                /* closed without an answer: the app sees a network error */
	text_fmt(&head, "HTTP/1.1 200 OK\r\nContent-Type: text/xml; charset=utf-8\r\nContent-Length: %lu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
	         (unsigned long)out.n);
	if (!put(1, head.p, head.n) || !put(1, out.p, out.n)) return 1;
	return failed ? 2 : 0;                                                /* answered, but not with everything: launchd's line shows it */
}

#ifdef __APPLE__
/* linked without crt1.o; dyld comes here */
void leo_weather_start(void) __attribute__((noreturn));
void leo_weather_start(void) { exit(main()); }
#endif
