/* name_test.c: is a good certificate refused when it belongs to another name? Uses app/tls_mbed.c itself. One connection per line, nothing is asked from the server. */
#include "../app/http.c"
#include "../app/tls_mbed.c"

static uint32_t seen;
static int look(void *p, mbedtls_x509_crt *c, int depth, uint32_t *flags) {
	seen |= *flags;
	return 0;
}

static int try(const char *server, const char *name) {
	http_line l;
	int why = 0;
	memset(&l, 0, sizeof l);
	l.fd = -1;
	strcpy(l.host, server);
	strcpy(l.port, "443");
	if (dial(&l, wall() + 12, NULL)) return 99;                     /* secure = 0: only the connection */
	seen = 0;
	mbedtls_ssl_conf_verify(&all.conf, look, NULL);
	tls *t = tls_open(l.fd, name, wall() + 20, NULL, &why);
	if (t) tls_close(t);
	close(l.fd);
	printf("%-26s as %-26s -> %d, reasons %x\n", server, name, t ? 0 : why, (unsigned)seen);
	return t ? 0 : why;
}

int main(void) {
	int bad = !tls_here();
	static const char *const servers[] = { "photon.komoot.io", "routing.openstreetmap.de", "tile.openstreetmap.org" };
	for (int i = 0; i < 3; i++) {
		bad |= try(servers[i], servers[i]) != 0;
		int r = try(servers[i], "maps.example.org");
		bad |= !r;                                                  /* never accepted, whatever the server says to a foreign name */
		if (r == TLS_DISTRUST && seen == MBEDTLS_X509_BADCERT_CN_MISMATCH) puts("   refused only because of the name");
	}
	puts(bad ? "WRONG" : "good");
	return bad;
}
