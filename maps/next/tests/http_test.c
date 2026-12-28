/* PC test of http.c against tests/server.py: http_test BASE [URL ...]; with URLs it only asks those (for https) */
#include "../app/http.h"
#include "../app/tls.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int bad, all;
#define OK(c) do { all++; if (!(c)) { bad++; printf("line %d: %s (status %d, %d bytes)\n", __LINE__, #c, a.status, a.bytes); } } while (0)
static http_answer a;
static http_line *l;
static volatile int stop;
static const char *base;
static int ask(const char *path, const char *etag, int seconds, int most) {
	char u[2600];
	free(a.data);
	snprintf(u, sizeof u, "%s%s", base, path);
	return http_get(l, u, etag, 604800, seconds, most, &stop, &a);
}
int main(int n, char **v) {
	base = v[1];
	l = http_new("HD2-Maps/1.0 (test)");
	if (n > 2) {
		for (int i = 2; i < n; i++) {
			free(a.data);
			double t = wall();
			http_get(l, v[i], NULL, 604800, 25, 4 << 20, NULL, &a);
			printf("%s -> %d, %d bytes, fresh %ld, etag %s, %.2f s\n", v[i], a.status, a.bytes, a.fresh, a.etag, wall() - t);
		}
		http_free(l);
		return 0;
	}
	OK(ask("/plain", 0, 5, 1000) == 200 && a.bytes == 5 && !strcmp(a.data, "hello") && a.fresh == 90 && !strcmp(a.etag, "\"e1\""));
	OK(ask("/plain", "\"e1\"", 5, 1000) == 304 && a.bytes == 0 && a.fresh == 90);
	OK(ask("/count", 0, 5, 1000) == 200 && atoi(a.data) == 3);               /* all on one connection */
	OK(ask("/chunks", 0, 5, 200000) == 200 && a.bytes == 100000 && a.data[99999] == 'x' && a.fresh == 604800);
	OK(ask("/count", 0, 5, 1000) == 200 && atoi(a.data) == 5);
	OK(ask("/closes", 0, 5, 1000) == 200 && !strcmp(a.data, "until the end"));
	OK(ask("/count", 0, 5, 1000) == 200 && atoi(a.data) == 1);
	OK(ask("/hangup", 0, 5, 1000) == 200);                                 /* says keep-alive and closes: the next one must still work */
	OK(ask("/plain", 0, 5, 1000) == 200 && a.bytes == 5);
	OK(ask("/go", 0, 5, 1000) == 200 && !strcmp(a.data, "hello"));
	OK(ask("/loop", 0, 5, 1000) == -3 && !a.data);
	OK(ask("/missing", 0, 5, 1000) == 404);
	OK(ask("/chunks", 0, 5, 5000) == -3 && !a.data);
	OK(ask("/short", 0, 5, 1000) == TLS_BROKEN && !a.data);
	OK(ask("/badchunk", 0, 5, 1000) == -3);
	OK(ask("/noise", 0, 5, 1000) == -3);
	OK(ask("/longhead", 0, 5, 1000) == -3);
	double t = wall();
	OK(ask("/slow", 0, 2, 1000) == TLS_LATE && wall() - t < 5.5);
	stop = 1; t = wall();
	OK(ask("/slow", 0, 9, 1000) == TLS_BROKEN && wall() - t < 3);
	stop = 0;
	OK(http_get(l, "http://127.0.0.1:1/x", 0, 1, 5, 100, 0, &a) < 0);
	OK(http_get(l, "ftp://x/", 0, 1, 5, 100, 0, &a) == -3 && http_get(l, "http://a@b/", 0, 1, 5, 100, 0, &a) == -3);
	OK(http_get(l, "http://127.0.0.1/a\r\nX: y", 0, 1, 5, 100, 0, &a) == -3);
	OK(tls_here() || http_get(l, "https://127.0.0.1/", 0, 1, 5, 100, 0, &a) == TLS_MISSING);
	http_free(l);
	printf("%d checks, %d wrong\n", all, bad);
	return bad != 0;
}
