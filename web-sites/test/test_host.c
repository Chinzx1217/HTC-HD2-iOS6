/* test_host ROOTS.PEM [-t] SITE...   leotls.c on the PC, driven in CFNetwork's order over a socket that never waits.
 * Each site twice: the second time with the session of the first. -t: a socket that takes and gives only a few bytes at a time.
 * web-speed's copy of web/test/test_host.c. The socket is read as CFNetwork does it: up to 32 KB at once into a buffer of its own. When the library
 * says "would block" while bytes are left in there, CFNetwork waits for bytes that never come: STALL, an error. 400 ms pass before the first read, so
 * that tickets and page are both here, as with Google on the phone. The third visit, +NAME: ended at the certificate question, then a second
 * connection, which must go on with the session of the first and must be asked about the certificate again.
 * A site written as !NAME must be refused because of its certificate; =NAME: the app switched its check off. */
#define HOST_TEST 1
#include LEOTLS
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

int kCFTypeArrayCallBacks, fakes, fake_top = 8, tight;
char fake_host[256], fake_id[300];
mbedtls_x509_crt fake_roots;
const void *kCCRandomDefault;
int CCRandomCopyBytes(const void *g, void *p, size_t n)
{
	int f = open("/dev/urandom", O_RDONLY);
	long r = read(f, p, n);
	(void)g;
	close(f);
	return r != (long)n;
}

static unsigned char store[32768];
static size_t stored;
static int stalls, stop_at_question, went_on, got;     /* bytes of the server up to the question */
static OSStatus rd(SSLConnectionRef c, void *p, size_t *n)      /* SocketStream::readFunc_NoLock of CFNetwork 609.1.4 */
{
	size_t want = *n, k;
	long r = 1;
	if (stored < want) {
		r = tight && rand() % 3 == 0 ? (errno = EAGAIN, -1) : recv(*(const int *)c, store + stored, tight ? 7 : sizeof store - stored, 0);
		if (r > 0) stored += (size_t)r, got += (int)r;
	}
	if (!stored && r <= 0) return *n = 0, !r ? -9806 : errno == EAGAIN || errno == EWOULDBLOCK ? -9803 : -9810;
	k = stored < want ? stored : want;
	memcpy(p, store, k);
	memmove(store, store + k, stored -= k);
	*n = k;
	return k == want ? 0 : -9803;
}
static OSStatus wr(SSLConnectionRef c, const void *p, size_t *n)
{
	size_t want = *n, ask = tight && want > 50 ? 50 : want;
	long r = tight && rand() % 2 ? (errno = EAGAIN, -1) : send(*(const int *)c, p, ask, 0);
	*n = r > 0 ? (size_t)r : 0;
	return r > 0 ? ((size_t)r == want ? 0 : -9803) : errno == EAGAIN || errno == EWOULDBLOCK ? -9803 : -9810;
}
static double now(void) { struct timeval t; gettimeofday(&t, 0); return (double)t.tv_sec + t.tv_usec / 1e6; }
static void wait_for(int fd, short what) { struct pollfd p = { fd, what, 0 }; (void)poll(&p, 1, tight ? 1 : 200); }

static int visit(const char *site, int check, char *text)
{
	struct addrinfo hint = { .ai_socktype = SOCK_STREAM, .ai_family = AF_INET }, *a = 0;
	int fd, e, asked = 0;
	SSLContextRef c;
	SSLProtocol v = 0;
	size_t n, total = 0;
	char head[600], *body = malloc(65536), first[40] = "";
	double start = now(), shaken;
	got = 0;
	strcpy(fake_host, site);
	snprintf(fake_id, sizeof fake_id, "%s:443", site);
	if (getaddrinfo(site, "443", &hint, &a)) { free(body); return sprintf(text, "no address"), 1; }
	fd = socket(AF_INET, SOCK_STREAM, 0);
	e = connect(fd, a->ai_addr, a->ai_addrlen);
	freeaddrinfo(a);
	if (e) { close(fd); free(body); return sprintf(text, "no connection"), 1; }
	fcntl(fd, F_SETFL, O_NONBLOCK);
	my_new(0, &c);
	if (check == 1) my_option(c, kSSLSessionOptionBreakOnServerAuth, 1);
	my_verify(c, check != 2);
	my_io(c, rd, wr);
	my_connection(c, &fd);
	for (;;) {
		e = my_handshake(c);
		if (e == -9841) {
			SecTrustRef t = 0;
			SecTrustResultType r = 0;
			++asked;
			went_on = got;
			if (my_trust(c, &t) || !t) { e = -1; break; }
			SecTrustEvaluate(t, &r);
			CFRelease(t);
			if (r != kSecTrustResultUnspecified) { e = -9807; break; }
			if (stop_at_question) { usleep(300000); e = -7; break; }
			continue;
		}
		if (e != -9803) break;
		if (now() - start > 25) { e = -2; break; }
		if (stored) ++stalls;
		wait_for(fd, POLLIN);
	}
	shaken = now() - start;
	my_version(c, &v);
	if (!e && check == 1 && asked != 1) e = -3;
	Shadow *s = find(c);
	char how[90] = "";
	if (!e) {
		snprintf(how, sizeof how, "%s %s", mbedtls_ssl_get_version(&s->ssl), mbedtls_ssl_get_ciphersuite(&s->ssl));
		int len = snprintf(head, sizeof head, "GET / HTTP/1.1\r\nHost: %s\r\nUser-Agent: Mozilla/5.0 (iPhone; CPU iPhone OS 6_1_6 like Mac OS X) AppleWebKit/536.26 (KHTML, like Gecko) Version/6.0 Mobile/10B500 Safari/8536.25\r\nAccept: */*\r\nConnection: close\r\n\r\n", site);
		while ((e = my_write(c, head, (size_t)len, &n)) == -9803 && !n) wait_for(fd, POLLOUT);
		if (e == -9803 && n == (size_t)len) e = 0;
		if (n != (size_t)len) e = -4;
		if (!tight) usleep(400000);
		while (!e && total < 300000 && now() - start < 40) {
			e = my_read(c, body, 60000, &n);
			if (n) {
				if (total < 39) memcpy(first + total, body, n < 39 - total ? n : 39 - total);
				total += n;
			}
			if (e == -9803) { e = 0; if (stored) ++stalls; wait_for(fd, POLLIN); my_write(c, 0, 0, &n); }
		}
	}
	first[strcspn(first, "\r\n")] = 0;
	sprintf(text, "%s | %.0f ms | '%s' %lu bytes, end %d", how, shaken * 1000, first, (unsigned long)total, e);
	if (stalls) { sprintf(text + strlen(text), " STALL %d", stalls); total = 0; e = -6; }
	my_close(c);
	my_gone(c);
	CFRelease(c);
	close(fd);
	stored = 0;
	stalls = 0;
	free(body);
	return !(total > 0) ? e ? e : -5 : 0;
}

int main(int argc, char **argv)
{
	int bad = 0;
	char text[400];
	mbedtls_x509_crt_init(&fake_roots);
	if (psa_crypto_init() || mbedtls_x509_crt_parse_file(&fake_roots, argv[1]) < 0) return puts("no roots"), 1;
	for (int i = 2; i < argc; ++i) {
		const char *h = argv[i];
		if (!strcmp(h, "-t")) { tight = !tight; continue; }
		if (*h == '+') {
			int first, e;
			for (int i = 0; i < KEEP; ++i) forget(&kept[i]);
			stop_at_question = 1;
			visit(h + 1, 1, text);
			first = went_on;
			stop_at_question = 0;
			e = visit(h + 1, 1, text);
			printf("%s %-26s %d until the question %d bytes, on the second connection %d; %s\n", e ? "FAIL" : went_on * 2 < first ? "ok  " : "full", h, e, first, went_on, text);
			bad += e != 0;
			continue;
		}
		int refuse = *h == '!', off = *h == '=';
		for (int k = 0; k < 2; ++k) {
			int e = visit(h + (refuse || off), off ? 2 : k + refuse == 2 ? 0 : 1, text), ok = refuse ? e == -9807 : !e;
			printf("%s %-26s %d %s\n", ok ? "ok  " : "FAIL", h, e, text);
			fflush(stdout);
			bad += !ok;
		}
	}
	fake_top = 4;
	SSLContextRef c;
	my_new(0, &c);
	my_io(c, rd, wr);
	if (my_handshake(c) != -1) { puts("FAIL: TLS 1.0 only must go to Apple's code"); ++bad; }
	my_gone(c);
	CFRelease(c);
	for (int i = 0; i < KEEP; ++i) forget(&kept[i]);
	printf("%d failed; objects left: %d, connections left: %s\n", bad, fakes, shadows ? "YES" : "none");
	return bad || fakes || shadows;
}
