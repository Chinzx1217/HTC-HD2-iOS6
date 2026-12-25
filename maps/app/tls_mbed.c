/* tls_mbed.c: TLS 1.2 and 1.3 with Mbed TLS 3.6 (Apache 2.0); library, settings and random numbers: the web folder's (web/NOTES.txt, 1).
 * The roots are in roots.h (from the Mozilla list, tools/make_roots.py): those of the servers this app asks, not all there are. */
#include "tls.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ssl.h"
#include "psa/crypto.h"
#include "mbedtls/x509_crt.h"
#include "roots.h"
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static struct {
	int state;                                              /* 1 = ready, -1 = cannot be used */
	mbedtls_x509_crt roots;
	mbedtls_ssl_config conf;
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context random;
	pthread_mutex_t lock;
} all = { .lock = PTHREAD_MUTEX_INITIALIZER };

struct tls { mbedtls_ssl_context s; int fd; };

/* the random numbers are the only thing the connections share while they run */
static int random_bytes(void *p, unsigned char *to, size_t n) {
	pthread_mutex_lock(&all.lock);
	int r = mbedtls_ctr_drbg_random(&all.random, to, n);
	pthread_mutex_unlock(&all.lock);
	return r;
}

static void start(void) {
	static const int suites[] = {
		MBEDTLS_TLS1_3_CHACHA20_POLY1305_SHA256, MBEDTLS_TLS1_3_AES_128_GCM_SHA256, MBEDTLS_TLS1_3_AES_256_GCM_SHA384,
		MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,    /* no AES in this processor: ChaCha is faster */
		MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
		MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384, 0 };
	static const uint16_t groups[] = { MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1, MBEDTLS_SSL_IANA_TLS_GROUP_X25519,             /* the fastest here first */
		MBEDTLS_SSL_IANA_TLS_GROUP_SECP384R1, MBEDTLS_SSL_IANA_TLS_GROUP_SECP521R1, 0 };
	all.state = -1;
	if (psa_crypto_init()) return;
	mbedtls_x509_crt_init(&all.roots);
	mbedtls_ssl_config_init(&all.conf);
	mbedtls_entropy_init(&all.entropy);
	mbedtls_ctr_drbg_init(&all.random);
	if (mbedtls_ctr_drbg_seed(&all.random, mbedtls_entropy_func, &all.entropy, (const unsigned char *)"HD2-Maps", 8)) return;
	const unsigned char *p = root_bytes;
	for (unsigned i = 0; i < sizeof root_sizes / sizeof *root_sizes; p += root_sizes[i++])
		if (mbedtls_x509_crt_parse_der_nocopy(&all.roots, p, root_sizes[i])) return;
	if (mbedtls_ssl_config_defaults(&all.conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT)) return;
	mbedtls_ssl_conf_authmode(&all.conf, MBEDTLS_SSL_VERIFY_REQUIRED);
	mbedtls_ssl_conf_ca_chain(&all.conf, &all.roots, NULL);
	mbedtls_ssl_conf_ciphersuites(&all.conf, suites);
	mbedtls_ssl_conf_groups(&all.conf, groups);
	mbedtls_ssl_conf_rng(&all.conf, random_bytes, NULL);
	all.state = 1;
}

int tls_here(void) {
	static pthread_once_t once = PTHREAD_ONCE_INIT;
	pthread_once(&once, start);
	return all.state == 1;
}

static int give(void *p, const unsigned char *from, size_t n) {
	int r = (int)send(((tls *)p)->fd, from, n, MSG_NOSIGNAL);
	return r >= 0 ? r : errno == EAGAIN || errno == EINTR ? MBEDTLS_ERR_SSL_WANT_WRITE : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

static int take(void *p, unsigned char *to, size_t n) {
	int r = (int)recv(((tls *)p)->fd, to, n, 0);
	return r >= 0 ? r : errno == EAGAIN || errno == EINTR ? MBEDTLS_ERR_SSL_WANT_READ : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

/* 1 = try again, else what to give back */
static int again(tls *t, int r, double until, volatile int *stop) {
	if (r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) return 1;     /* TLS 1.3 sends them between the answers */
	if (r != MBEDTLS_ERR_SSL_WANT_READ && r != MBEDTLS_ERR_SSL_WANT_WRITE) return TLS_BROKEN;
	r = wait_fd(t->fd, r == MBEDTLS_ERR_SSL_WANT_WRITE, until, stop);
	return r ? r : 1;
}

tls *tls_open(int fd, const char *host, double until, volatile int *stop, int *why) {
	*why = TLS_MISSING;
	tls *t = tls_here() ? calloc(1, sizeof *t) : NULL;
	if (!t) return NULL;
	*why = TLS_BROKEN;
	t->fd = fd;
	mbedtls_ssl_init(&t->s);
	int r = mbedtls_ssl_setup(&t->s, &all.conf);
	if (!r) r = mbedtls_ssl_set_hostname(&t->s, host);
	if (!r) {
		mbedtls_ssl_set_bio(&t->s, t, give, take, NULL);
		while ((r = mbedtls_ssl_handshake(&t->s))) {
			if (r == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED) { *why = TLS_DISTRUST; break; }
			int w = again(t, r, until, stop);
			if (w < 0) { *why = w; break; }
		}
	}
	if (!r && mbedtls_ssl_get_verify_result(&t->s)) { *why = TLS_DISTRUST; r = -1; }
	if (!r) { *why = 0; return t; }
	mbedtls_ssl_free(&t->s);
	free(t);
	return NULL;
}

int tls_read(tls *t, char *to, int n, double until, volatile int *stop) {
	for (;;) {
		int r = mbedtls_ssl_read(&t->s, (unsigned char *)to, (size_t)n);
		if (r > 0) return r;
		if (r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY) return 0;
		if (!r) return TLS_BROKEN;                          /* cut off without a word: not the end of an answer */
		if ((r = again(t, r, until, stop)) < 0) return r;
	}
}

int tls_write(tls *t, const char *from, int n, double until, volatile int *stop) {
	while (n > 0) {
		int r = mbedtls_ssl_write(&t->s, (const unsigned char *)from, (size_t)n);
		if (r > 0) { from += r; n -= r; continue; }
		if ((r = again(t, r, until, stop)) < 0) return r;
	}
	return 0;
}

void tls_close(tls *t) {
	mbedtls_ssl_close_notify(&t->s);
	mbedtls_ssl_free(&t->s);
	free(t);
}
