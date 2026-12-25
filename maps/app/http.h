/* http: GET over http and https, own code on BSD sockets. No cookies, no login; the program names itself honestly.
 * tests/http_test.c runs the same file on the PC. */
#ifndef HTTP_H
#define HTTP_H

typedef struct http_line http_line;                         /* one connection; it stays open for the next question to the same server */
typedef struct {
	int status;                                             /* of the server, or < 0: see tls.h, -3 = no sensible answer */
	char *data;                                             /* free() it; a 0 stands behind it */
	int bytes;
	long fresh;                                             /* seconds the answer may be used without asking again */
	char etag[96];
} http_answer;

http_line *http_new(const char *agent);
void http_free(http_line *l);
/* ETAG may be NULL; with it the status can be 304: what is stored is still right. FRESH_DEFAULT: when the server says nothing. Returns a->status. */
int http_get(http_line *l, const char *url, const char *etag, long fresh_default, int seconds, int most, volatile int *stop, http_answer *a);
#endif
