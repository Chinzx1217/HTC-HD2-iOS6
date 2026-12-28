/* leo-tls.dylib: TLS 1.2 and 1.3 with today's ciphers for the network code of iOS 6 (CFNetwork), by Mbed TLS.
 *
 * CFNetwork calls Apple's Secure Transport over pointers in its own data. This library, loaded into an app at its start, puts its own
 * functions in twenty of these places. An ordinary client connection then gets its handshake and its records from Mbed TLS; the socket,
 * HTTP, cookies and all of WebKit stay Apple's.
 *
 * WHO CHECKS THE CERTIFICATE: iOS, as before. The chain of the server goes into a SecTrust with the SSL policy and the host name, and
 * no byte of the app is sent or handed out before the answer. The signature of the handshake itself is checked by Mbed TLS.
 *
 * Left to Apple's code: servers, connections with a client certificate or with a check switched off by the app, and those that CFNetwork
 * itself limits to TLS 1.1 or older (its second try with very old servers). When anything is not as expected at the start, all of it.
 */
#ifdef HOST_TEST
#include "fake_ios.h"
#else
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#include <Security/SecureTransport.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#endif
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/ssl.h"
#include "mbedtls/ssl_ciphersuites.h"
#include "psa/crypto.h"

enum { OK = 0, WOULD_BLOCK = -9803, BAD_CHAIN = -9807, CLOSED_GRACEFUL = -9805, CLOSED_ABORT = -9806, INTERNAL = -9810, ALERT_HANDSHAKE = -9824,
       BAD_RECORD = -9846, PEER_VERSION = -9836, AUTH_COMPLETED = -9841, PROTOCOL = -9800 };
enum { FRESH, APPLE, SHAKING, ASKED, OPEN, CLOSED, DEAD };
enum { HOST_MAX = 256, KEEP = 24, QUEUE_MAX = 4 << 20, TLS12 = 8 };

typedef struct Shadow {
	struct Shadow *next;
	SSLContextRef ctx;
	SSLConnectionRef connection;
	SSLReadFunc read;
	SSLWriteFunc write;
	int state, error;
	unsigned char dry;                      /* the last look at the socket found nothing more */
	unsigned char ask, no_check, leave;     /* the app wants to check the certificate; it wants no check; Apple's code must do it */
	unsigned char *queue;                   /* records that the socket did not take yet */
	size_t queued, room;
	mbedtls_ssl_context ssl;
	CFArrayRef chain;
	SecTrustRef trust;
	char host[HOST_MAX];
	void *id;
	size_t id_size;
} Shadow;

/* sessions to go on with, so that the next connection to the same server is quick. The chain is kept with each: a connection that goes on with a session
 * asks iOS about the certificate again, every time, as a new one does. */
typedef struct { void *id; size_t id_size; char host[HOST_MAX]; mbedtls_ssl_session session; CFArrayRef chain; unsigned age; } Kept;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Shadow *shadows;
static Kept kept[KEEP];
static unsigned clock_;
static int ready;                               /* 0 not tried, 1 yes, -1 no */
static mbedtls_entropy_context entropy;
static mbedtls_ctr_drbg_context drbg;
static mbedtls_ssl_config config;

/* ChaCha20 first: this processor has no AES instructions */
static const int suites[] = {
	MBEDTLS_TLS1_3_CHACHA20_POLY1305_SHA256, MBEDTLS_TLS1_3_AES_128_GCM_SHA256, MBEDTLS_TLS1_3_AES_256_GCM_SHA384,
	MBEDTLS_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
	MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
	MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
	MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA256, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA256,
	MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA,
	MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA384, MBEDTLS_TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA,
	MBEDTLS_TLS_RSA_WITH_AES_128_GCM_SHA256, MBEDTLS_TLS_RSA_WITH_AES_256_GCM_SHA384, MBEDTLS_TLS_RSA_WITH_AES_128_CBC_SHA256,
	MBEDTLS_TLS_RSA_WITH_AES_128_CBC_SHA, MBEDTLS_TLS_RSA_WITH_AES_256_CBC_SHA, 0 };
/* X25519 first: TLS 1.3 sends a key only for the first. Google, YouTube, Facebook, X and Cloudflare turn a P-256 key down and ask for X25519, one more
 * round trip and a second key; the others take what comes. */
static const uint16_t groups[] = { MBEDTLS_SSL_IANA_TLS_GROUP_X25519, MBEDTLS_SSL_IANA_TLS_GROUP_SECP256R1, MBEDTLS_SSL_IANA_TLS_GROUP_SECP384R1,
	MBEDTLS_SSL_IANA_TLS_GROUP_SECP521R1, 0 };

static int prepare(void)                        /* with the lock */
{
	if (ready) return ready > 0;
	ready = -1;
	mbedtls_entropy_init(&entropy);
	mbedtls_ctr_drbg_init(&drbg);
	mbedtls_ssl_config_init(&config);
	if (psa_crypto_init() != PSA_SUCCESS || mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy, 0, 0) ||
	    mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT))
		return 0;
	mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &drbg);
	mbedtls_ssl_conf_min_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_2);
	mbedtls_ssl_conf_max_tls_version(&config, MBEDTLS_SSL_VERSION_TLS1_3);
	mbedtls_ssl_conf_ciphersuites(&config, suites);
	mbedtls_ssl_conf_groups(&config, groups);
	/* not "no check": iOS checks the chain, see check() and AUTH_COMPLETED */
	mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_NONE);
	mbedtls_ssl_conf_session_tickets(&config, MBEDTLS_SSL_SESSION_TICKETS_ENABLED);
	mbedtls_ssl_conf_tls13_enable_signal_new_session_tickets(&config, MBEDTLS_SSL_TLS1_3_SIGNAL_NEW_SESSION_TICKETS_ENABLED);
	ready = 1;
	return 1;
}

static Shadow *find(SSLContextRef c)
{
	Shadow *s;
	(void)pthread_mutex_lock(&lock);
	for (s = shadows; s && s->ctx != c; s = s->next) ;
	(void)pthread_mutex_unlock(&lock);
	return s;
}
static Shadow *mine(SSLContextRef c)            /* only a connection that Mbed TLS does */
{
	Shadow *s = find(c);
	return s && s->state >= SHAKING ? s : 0;
}

#ifndef HOST_TEST
extern OSStatus SSLSetAllowAnonymousCiphers(SSLContextRef c, Boolean on);
extern OSStatus SSLGetCertificate(SSLContextRef c, CFArrayRef *certs);
#endif

/* ---- the socket ---- */
static int flush(Shadow *s)                     /* OK, WOULD_BLOCK or an error of the socket */
{
	size_t done = 0;
	int e = OK;
	while (done < s->queued && !e) {
		size_t n = s->queued - done;
		e = (int)s->write(s->connection, s->queue + done, &n);
		if (e && e != WOULD_BLOCK) break;
		done += n;
		if (!e && !n) e = WOULD_BLOCK;
	}
	if (done) {
		s->queued -= done;
		(void)memmove(s->queue, s->queue + done, s->queued);
	}
	return s->queued || (e && e != WOULD_BLOCK) ? e : OK;
}
static int out(void *p, const unsigned char *data, size_t size)
{
	Shadow *s = p;
	if (size > s->room - s->queued) {
		size_t room = (s->queued + size + 8191) & ~(size_t)4095;
		unsigned char *q = room > QUEUE_MAX ? 0 : realloc(s->queue, room);
		if (!q) return MBEDTLS_ERR_SSL_ALLOC_FAILED;
		s->queue = q;
		s->room = room;
	}
	(void)memcpy(s->queue + s->queued, data, size);
	s->queued += size;
	return (int)size;
}
static int in(void *p, unsigned char *data, size_t size)
{
	Shadow *s = p;
	size_t n = size;
	int e = (int)s->read(s->connection, data, &n);
	s->dry = !n && (!e || e == WOULD_BLOCK);
	if (n && (!e || e == WOULD_BLOCK)) return (int)n;
	if (!e || e == WOULD_BLOCK) return MBEDTLS_ERR_SSL_WANT_READ;
	s->error = e;
	return MBEDTLS_ERR_SSL_CONN_EOF;
}
/* Mbed TLS says WANT_READ also when it only wants to be called once more (for every session ticket, for instance), while the next records are here
 * already, in the socket or in CFNetwork's own buffer of 32 KB. CFNetwork would then wait for the NEXT bytes of the server. www.google.com sends its
 * tickets together with the page and nothing after it: the page lay here unread until the connection ended. Only a dry socket is a reason to wait. */
static int once_more(const Shadow *s, int e, int *tries)
{
	return e == MBEDTLS_ERR_SSL_WANT_READ && !s->dry && ++*tries < 1000;
}

/* ---- sessions ---- */
static int same(const Kept *k, const Shadow *s)
{
	return k->id && k->id_size == s->id_size && !memcmp(k->id, s->id, s->id_size) && !strcmp(k->host, s->host);
}
static void forget(Kept *k)
{
	if (!k->id) return;
	free(k->id);
	mbedtls_ssl_session_free(&k->session);
	if (k->chain) CFRelease(k->chain);
	(void)memset(k, 0, sizeof *k);
}
static void keep(Shadow *s)
{
	mbedtls_ssl_session now;
	Kept *k = kept;
	if (!s->id) return;
	mbedtls_ssl_session_init(&now);
	if (mbedtls_ssl_get_session(&s->ssl, &now)) {
		mbedtls_ssl_session_free(&now);
		return;
	}
	(void)pthread_mutex_lock(&lock);
	for (int i = 0; i < KEEP; ++i) {
		if (same(&kept[i], s)) { k = &kept[i]; break; }
		if (kept[i].age < k->age) k = &kept[i];
	}
	forget(k);
	k->id = malloc(s->id_size);
	if (k->id) {
		(void)memcpy(k->id, s->id, s->id_size);
		k->id_size = s->id_size;
		(void)memcpy(k->host, s->host, sizeof k->host);
		k->session = now;
		k->chain = (CFArrayRef)CFRetain(s->chain);
		k->age = ++clock_;
	} else mbedtls_ssl_session_free(&now);
	(void)pthread_mutex_unlock(&lock);
}
static void again(Shadow *s)                    /* with the lock */
{
	for (int i = 0; s->id && i < KEEP; ++i)
		if (same(&kept[i], s) && !mbedtls_ssl_set_session(&s->ssl, &kept[i].session)) {
			s->chain = (CFArrayRef)CFRetain(kept[i].chain);
			return;
		}
}

/* ---- the certificate ---- */
static int chain_of(Shadow *s)
{
	const mbedtls_x509_crt *c = mbedtls_ssl_get_peer_cert(&s->ssl);
	CFMutableArrayRef a;
	if (!c || !c->raw.p) return s->chain ? OK : BAD_CHAIN;       /* an earlier session goes on: its chain, checked again below */
	a = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
	for (; a && c && c->raw.p; c = c->next) {
		CFDataRef d = CFDataCreate(0, c->raw.p, (CFIndex)c->raw.len);
		SecCertificateRef one = d ? SecCertificateCreateWithData(0, d) : 0;
		if (d) CFRelease(d);
		if (!one) {
			CFRelease(a);
			return BAD_CHAIN;
		}
		CFArrayAppendValue(a, one);
		CFRelease(one);
	}
	if (!a || !CFArrayGetCount(a)) {
		if (a) CFRelease(a);
		return BAD_CHAIN;
	}
	/* an earlier session goes on: Mbed TLS keeps only the server's own certificate of it, the chain is with us */
	if (s->chain && CFArrayGetCount(a) == 1 && CFEqual(CFArrayGetValueAtIndex(a, 0), CFArrayGetValueAtIndex(s->chain, 0))) {
		CFRelease(a);
		return OK;
	}
	if (s->chain) CFRelease(s->chain);
	s->chain = a;
	return OK;
}
/* ---- roots that are newer than iOS 6 ----
 * iOS judges every chain as before. Only when a certificate of the chain names one of these public roots as its issuer, that root is handed to the
 * same SecTrust as one more anchor, beside all of iOS's own. Signatures, dates, host name and everything else stay iOS's decision. */
#include "more_roots.inc"

static size_t der_head(const unsigned char *p, const unsigned char *e, const unsigned char **body)      /* length of the contents, 0 = bad */
{
	size_t n, k;
	if (e - p < 2) return 0;
	n = p[1];
	p += 2;
	if (n & 0x80) {
		k = n & 0x7f;
		if (!k || k > 3 || (size_t)(e - p) < k) return 0;
		for (n = 0; k; --k) n = n << 8 | *p++;
	}
	if ((size_t)(e - p) < n) return 0;
	*body = p;
	return n;
}
/* the whole Name of the issuer (which = 0) or the subject (1) of a certificate */
static size_t name_of(const unsigned char *p, size_t size, int which, const unsigned char **name)
{
	const unsigned char *e = p + size, *b;
	size_t n;
	int skip = which ? 4 : 2;                       /* serial number, signature, (issuer, dates) */
	for (int i = 0; i < 2; ++i) {                   /* Certificate, TBSCertificate */
		if (!(n = der_head(p, e, &b)) || *p != 0x30) return 0;
		p = b;
		e = b + n;
	}
	if (p < e && *p == 0xa0) {                      /* version */
		if (!(n = der_head(p, e, &b))) return 0;
		p = b + n;
	}
	for (; skip; --skip) {
		if (!(n = der_head(p, e, &b))) return 0;
		p = b + n;
	}
	if (!(n = der_head(p, e, &b)) || *p != 0x30) return 0;
	*name = p;
	return (size_t)(b - p) + n;
}
static int add_roots(Shadow *s)
{
	enum { ROOTS = sizeof more_roots / sizeof *more_roots };
	unsigned char used[ROOTS] = { 0 };
	CFMutableArrayRef a = 0;
	int e = OK;
	for (CFIndex i = CFArrayGetCount(s->chain); i-- > 0;) {
		CFDataRef d = SecCertificateCopyData((SecCertificateRef)(uintptr_t)CFArrayGetValueAtIndex(s->chain, i));
		const unsigned char *issuer, *subject;
		size_t n = d ? name_of(CFDataGetBytePtr(d), (size_t)CFDataGetLength(d), 0, &issuer) : 0;
		for (unsigned r = 0; n && r < ROOTS; ++r) {
			if (used[r] || name_of(more_roots[r].der, more_roots[r].size, 1, &subject) != n || memcmp(issuer, subject, n)) continue;
			CFDataRef x = CFDataCreate(0, more_roots[r].der, (CFIndex)more_roots[r].size);
			SecCertificateRef c = x ? SecCertificateCreateWithData(0, x) : 0;
			used[r] = 1;
			if (x) CFRelease(x);
			if (!a) a = CFArrayCreateMutable(0, 0, &kCFTypeArrayCallBacks);
			if (a && c) CFArrayAppendValue(a, c);
			if (c) CFRelease(c);
		}
		if (d) CFRelease(d);
	}
	if (!a) return OK;
	if (CFArrayGetCount(a))                         /* the second call: iOS's own roots stay valid too */
		e = SecTrustSetAnchorCertificates(s->trust, a) || SecTrustSetAnchorCertificatesOnly(s->trust, 0) ? BAD_CHAIN : OK;
	CFRelease(a);
	return e;
}
static int make_trust(Shadow *s)
{
	CFStringRef host = s->host[0] ? CFStringCreateWithCString(0, s->host, kCFStringEncodingUTF8) : 0;
	SecPolicyRef policy;
	int e = s->host[0] && !host;
	if (e) return BAD_CHAIN;
	policy = SecPolicyCreateSSL(1, host);
	if (host) CFRelease(host);
	if (!policy) return BAD_CHAIN;
	e = SecTrustCreateWithCertificates(s->chain, policy, &s->trust) || !s->trust;
	CFRelease(policy);
	return e ? BAD_CHAIN : add_roots(s);
}
static int check(Shadow *s)
{
	SecTrustResultType r = kSecTrustResultInvalid;
	return !SecTrustEvaluate(s->trust, &r) && (r == kSecTrustResultProceed || r == kSecTrustResultUnspecified) ? OK : BAD_CHAIN;
}

/* ---- the connection ---- */
static int translate(const Shadow *s, int e)
{
	switch (e) {
	case MBEDTLS_ERR_SSL_WANT_READ: case MBEDTLS_ERR_SSL_WANT_WRITE: return WOULD_BLOCK;
	case MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY: return CLOSED_GRACEFUL;
	case MBEDTLS_ERR_SSL_CONN_EOF: return s->error ? s->error : CLOSED_ABORT;
	case MBEDTLS_ERR_SSL_FATAL_ALERT_MESSAGE: case MBEDTLS_ERR_SSL_HANDSHAKE_FAILURE: return ALERT_HANDSHAKE;
	case MBEDTLS_ERR_SSL_BAD_PROTOCOL_VERSION: return PEER_VERSION;
	case MBEDTLS_ERR_SSL_BAD_CERTIFICATE: return BAD_CHAIN;
	case MBEDTLS_ERR_SSL_INVALID_MAC: case MBEDTLS_ERR_SSL_INVALID_RECORD: return BAD_RECORD;
	case MBEDTLS_ERR_SSL_ALLOC_FAILED: return INTERNAL;
	default: return PROTOCOL;
	}
}
static int dead(Shadow *s, int e)
{
	(void)flush(s);                                 /* the alert, if there is one */
	s->state = DEAD;
	s->error = e;
	return e;
}

static int is_address(const char *h)
{
	const char *p = h;
	if (strchr(h, ':')) return 1;
	while ((*p >= '0' && *p <= '9') || *p == '.') ++p;
	return !*p;
}
static int begin(Shadow *s)                     /* first handshake call: Mbed TLS or Apple? */
{
	SSLProtocol top = 0;
	size_t n = sizeof s->host - 1;
	const void *id = 0;
	CFArrayRef own = 0;
	int good = 0;
	s->state = APPLE;
	if (s->leave || !s->read || !s->write || SSLGetProtocolVersionMax(s->ctx, &top) || (int)top < TLS12) return 0;
	if (!SSLGetCertificate(s->ctx, &own) && own) return 0;
	if (SSLGetPeerDomainName(s->ctx, s->host, &n)) return 0;
	s->host[n < sizeof s->host ? n : 0] = 0;
	while ((n = strlen(s->host)) && s->host[n - 1] == '.') s->host[n - 1] = 0;
	(void)pthread_mutex_lock(&lock);
	if (prepare()) {
		mbedtls_ssl_init(&s->ssl);
		if (!mbedtls_ssl_setup(&s->ssl, &config) && !mbedtls_ssl_set_hostname(&s->ssl, s->host[0] && !is_address(s->host) ? s->host : 0)) {
			mbedtls_ssl_set_bio(&s->ssl, s, out, in, 0);
			n = 0;
			if (!SSLGetPeerID(s->ctx, &id, &n) && id && n && (s->id = malloc(n))) {
				(void)memcpy(s->id, id, n);
				s->id_size = n;
			}
			again(s);
			s->state = SHAKING;
			good = 1;
		} else mbedtls_ssl_free(&s->ssl);
	}
	(void)pthread_mutex_unlock(&lock);
	return good;
}
static int shake(Shadow *s)
{
	int e, tries = 0;
	if (s->state == DEAD) return s->error;
	if (s->state == CLOSED) return CLOSED_GRACEFUL;
	if (s->state == ASKED) {                        /* CFNetwork goes on after AUTH_COMPLETED: the certificate was accepted */
		s->state = OPEN;
		if (mbedtls_ssl_get_version_number(&s->ssl) == MBEDTLS_SSL_VERSION_TLS1_2) keep(s);
	}
	if (s->state == OPEN) return OK;
	do {
		s->dry = 0;
		e = mbedtls_ssl_handshake(&s->ssl);
	} while (e == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET || once_more(s, e, &tries));
	if (e == MBEDTLS_ERR_SSL_WANT_READ || e == MBEDTLS_ERR_SSL_WANT_WRITE) {
		e = flush(s);
		return e && e != WOULD_BLOCK ? dead(s, e) : WOULD_BLOCK;
	}
	if (e) return dead(s, translate(s, e));
	e = flush(s);
	if (e && e != WOULD_BLOCK) return dead(s, e);
	if (chain_of(s) || make_trust(s)) return dead(s, BAD_CHAIN);
	s->state = ASKED;
	if (s->ask) return AUTH_COMPLETED;
	if (!s->no_check && check(s)) return dead(s, BAD_CHAIN);
	return shake(s);
}

static void end(Shadow *s)
{
	if (s->state >= SHAKING) mbedtls_ssl_free(&s->ssl);
	if (s->queue) mbedtls_platform_zeroize(s->queue, s->room);
	free(s->queue);
	free(s->id);
	if (s->chain) CFRelease(s->chain);
	if (s->trust) CFRelease(s->trust);
	free(s);
}

/* ---- in the places of Apple's functions ---- */
extern OSStatus _SSLNewContext(Boolean server, SSLContextRef *made);
extern OSStatus _SSLCopyPeerCertificates(SSLContextRef c, CFArrayRef *certs);
extern OSStatus _SSLSetEnableCertVerify(SSLContextRef c, Boolean on);
extern OSStatus _SSLSetAllowsExpiredCerts(SSLContextRef c, Boolean on);
extern OSStatus _SSLSetAllowsExpiredRoots(SSLContextRef c, Boolean on);
extern OSStatus _SSLSetAllowsAnyRoot(SSLContextRef c, Boolean on);

static OSStatus my_new(Boolean server, SSLContextRef *made)
{
	OSStatus e = _SSLNewContext(server, made);
	Shadow *s = e || server || !*made ? 0 : calloc(1, sizeof *s);
	if (s) {
		s->ctx = *made;
		(void)pthread_mutex_lock(&lock);
		s->next = shadows;
		shadows = s;
		(void)pthread_mutex_unlock(&lock);
	}
	return e;
}
static void my_gone(SSLContextRef c)            /* from the end of Apple's context */
{
	Shadow *s, **p;
	(void)pthread_mutex_lock(&lock);
	for (p = &shadows; (s = *p) && s->ctx != c; p = &s->next) ;
	if (s) *p = s->next;
	(void)pthread_mutex_unlock(&lock);
	if (s) end(s);
}
static OSStatus my_io(SSLContextRef c, SSLReadFunc r, SSLWriteFunc w)
{
	Shadow *s = find(c);
	if (s && s->state == FRESH) {
		s->read = r;
		s->write = w;
	}
	return SSLSetIOFuncs(c, r, w);
}
static OSStatus my_connection(SSLContextRef c, SSLConnectionRef to)
{
	Shadow *s = find(c);
	if (s) s->connection = to;
	return SSLSetConnection(c, to);
}
static OSStatus my_option(SSLContextRef c, SSLSessionOption o, Boolean on)
{
	Shadow *s = find(c);
	if (s && o == kSSLSessionOptionBreakOnServerAuth) s->ask = on != 0;
	return SSLSetSessionOption(c, o, on);
}
static OSStatus my_verify(SSLContextRef c, Boolean on)
{
	Shadow *s = find(c);
	if (s) s->no_check = !on;
	return _SSLSetEnableCertVerify(c, on);
}
static void leave(SSLContextRef c, int yes)
{
	Shadow *s = yes ? find(c) : 0;
	if (s) s->leave = 1;
}
static OSStatus my_expired(SSLContextRef c, Boolean on) { leave(c, on); return _SSLSetAllowsExpiredCerts(c, on); }
static OSStatus my_expired_root(SSLContextRef c, Boolean on) { leave(c, on); return _SSLSetAllowsExpiredRoots(c, on); }
static OSStatus my_any_root(SSLContextRef c, Boolean on) { leave(c, on); return _SSLSetAllowsAnyRoot(c, on); }
static OSStatus my_anonymous(SSLContextRef c, Boolean on) { leave(c, on); return SSLSetAllowAnonymousCiphers(c, on); }

static OSStatus my_handshake(SSLContextRef c)
{
	Shadow *s = find(c);
	if (!s || s->state == APPLE || (s->state == FRESH && !begin(s))) return SSLHandshake(c);
	return shake(s);
}
static OSStatus my_read(SSLContextRef c, void *data, size_t size, size_t *got)
{
	Shadow *s = find(c);
	int e, tries = 0;
	if (!s || s->state == APPLE || (s->state == FRESH && !begin(s))) return SSLRead(c, data, size, got);
	*got = 0;
	if (s->state != OPEN && (e = shake(s))) return e;
	e = flush(s);
	if (e && e != WOULD_BLOCK) return dead(s, e);
	if (!size) return OK;
	do {                                            /* one record at the most, as Apple's */
		s->dry = 0;
		e = mbedtls_ssl_read(&s->ssl, data, size > 0x7fffffff ? 0x7fffffff : size);
		if (e == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) keep(s);
	} while (e == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET || once_more(s, e, &tries));
	if (s->queued) (void)flush(s);                  /* an answer to a key update */
	if (e > 0) {
		*got = (size_t)e;
		return OK;
	}
	e = e ? translate(s, e) : CLOSED_GRACEFUL;
	if (e == CLOSED_GRACEFUL) s->state = CLOSED;
	else if (e != WOULD_BLOCK) (void)dead(s, e);
	return e;
}
static OSStatus my_write(SSLContextRef c, const void *data, size_t size, size_t *taken)
{
	Shadow *s = find(c);
	int e;
	if (!s || s->state == APPLE || (s->state == FRESH && !begin(s))) return SSLWrite(c, data, size, taken);
	*taken = 0;
	if (s->state != OPEN && (e = shake(s))) return e;
	if ((e = flush(s))) return e == WOULD_BLOCK ? e : dead(s, e);
	while (*taken < size) {                         /* all of it is taken; what the socket refuses waits in the queue */
		e = mbedtls_ssl_write(&s->ssl, (const unsigned char *)data + *taken, size - *taken);
		if (e == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) {
			keep(s);
			continue;
		}
		if (e <= 0) return dead(s, translate(s, e));
		*taken += (size_t)e;
	}
	e = flush(s);
	return e && e != WOULD_BLOCK ? dead(s, e) : e;
}
/* CFNetwork ends its first connection to a server at the certificate question and makes a second one after the answer. The tickets of the first are
 * mostly here by now: with them the second needs no certificates and no signature. The question itself comes again, see "sessions". */
static void last_look(Shadow *s)
{
	unsigned char none[1];
	int e, tries = 0;
	if (!s->id) return;
	if (mbedtls_ssl_get_version_number(&s->ssl) == MBEDTLS_SSL_VERSION_TLS1_2) {
		keep(s);
		return;
	}
	do {
		s->dry = 0;
		e = mbedtls_ssl_read(&s->ssl, none, sizeof none);
		if (e == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET) keep(s);
	} while (e == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET || once_more(s, e, &tries));
}
static OSStatus my_close(SSLContextRef c)
{
	Shadow *s = mine(c);
	int e;
	if (!s) return SSLClose(c);
	if (s->state == ASKED) last_look(s);
	if (s->state == OPEN || s->state == ASKED) (void)mbedtls_ssl_close_notify(&s->ssl);
	e = s->state == DEAD ? OK : flush(s);
	if (s->state != DEAD) s->state = CLOSED;
	return e == WOULD_BLOCK ? e : OK;
}
static OSStatus my_trust(SSLContextRef c, SecTrustRef *trust)
{
	Shadow *s = mine(c);
	if (!s) return SSLCopyPeerTrust(c, trust);
	if (!trust) return -50;
	*trust = s->trust ? (SecTrustRef)CFRetain(s->trust) : 0;
	return OK;
}
static OSStatus my_certificates(SSLContextRef c, CFArrayRef *certs)
{
	Shadow *s = mine(c);
	if (!s) return _SSLCopyPeerCertificates(c, certs);
	if (!certs) return -50;
	*certs = s->chain ? (CFArrayRef)CFRetain(s->chain) : 0;
	return s->chain ? OK : -9808;                   /* no certificate yet */
}
static OSStatus my_session_state(SSLContextRef c, SSLSessionState *state)
{
	Shadow *s = mine(c);
	if (!s) return SSLGetSessionState(c, state);
	*state = s->state <= ASKED ? kSSLHandshake : s->state == OPEN ? kSSLConnected : s->state == CLOSED ? kSSLClosed : kSSLAborted;
	return OK;
}
static OSStatus my_version(SSLContextRef c, SSLProtocol *version)
{
	Shadow *s = mine(c);
	if (!s) return SSLGetNegotiatedProtocolVersion(c, version);
	*version = s->state == OPEN || s->state == ASKED ? (SSLProtocol)TLS12 : (SSLProtocol)0;       /* iOS 6 has no name for 1.3 */
	return OK;
}

#ifndef HOST_TEST
/* ---- getting into the places ---- */
#define PLACE(old, new) { (const void *)old, (const void *)new }
static const struct { const void *old, *new; } places[] = {
	PLACE(_SSLNewContext, my_new), PLACE(SSLSetIOFuncs, my_io), PLACE(SSLSetConnection, my_connection), PLACE(SSLSetSessionOption, my_option),
	PLACE(_SSLSetEnableCertVerify, my_verify), PLACE(_SSLSetAllowsExpiredCerts, my_expired), PLACE(_SSLSetAllowsExpiredRoots, my_expired_root),
	PLACE(_SSLSetAllowsAnyRoot, my_any_root), PLACE(SSLSetAllowAnonymousCiphers, my_anonymous), PLACE(SSLHandshake, my_handshake),
	PLACE(SSLRead, my_read), PLACE(SSLWrite, my_write), PLACE(SSLClose, my_close), PLACE(SSLCopyPeerTrust, my_trust),
	PLACE(_SSLCopyPeerCertificates, my_certificates), PLACE(SSLGetSessionState, my_session_state), PLACE(SSLGetNegotiatedProtocolVersion, my_version) };
enum { PLACES = sizeof places / sizeof *places };

typedef struct { CFIndex version; const char *name; void (*init)(CFTypeRef); CFTypeRef (*copy)(CFAllocatorRef, CFTypeRef); void (*finalize)(CFTypeRef); } Class;
extern const Class *_CFRuntimeGetClassWithTypeID(CFTypeID id);
static void (*apples_end)(CFTypeRef);
static void context_end(CFTypeRef c)
{
	my_gone((SSLContextRef)(uintptr_t)c);
	apples_end(c);
}

__attribute__((constructor)) static void start(void)
{
	const struct mach_header *h = 0;
	intptr_t slide = 0;
	const void **slot[PLACES] = { 0 };
	unsigned found = 0;
	Class *k;
	static const char want[] = "/CFNetwork.framework/CFNetwork";
	for (uint32_t i = _dyld_image_count(); i-- && !h;) {
		const char *n = _dyld_get_image_name(i);
		size_t l = n ? strlen(n) : 0;
		if (l >= sizeof want - 1 && !strcmp(n + l - (sizeof want - 1), want)) {
			h = _dyld_get_image_header(i);
			slide = _dyld_get_image_vmaddr_slide(i);
		}
	}
	if (!h) return;                                 /* an app without the network */
	const struct load_command *c = (const struct load_command *)(h + 1);
	for (uint32_t i = 0; i < h->ncmds; ++i, c = (const struct load_command *)((const char *)c + c->cmdsize)) {
		const struct segment_command *g = (const struct segment_command *)c;
		const struct section *x = (const struct section *)(g + 1);
		if (c->cmd != LC_SEGMENT || strcmp(g->segname, "__DATA")) continue;
		for (uint32_t j = 0; j < g->nsects; ++j, ++x) {
			if ((x->flags & SECTION_TYPE) != S_LAZY_SYMBOL_POINTERS) continue;
			const void **p = (const void **)(x->addr + (uintptr_t)slide), **e = p + x->size / sizeof *p;
			for (; p < e; ++p)
				for (unsigned q = 0; q < PLACES; ++q)
					if (*p == places[q].old && !slot[q]) {
						slot[q] = p;
						++found;
					}
		}
	}
	/* all or nothing: a half changed set would mix the two */
	k = (Class *)(uintptr_t)_CFRuntimeGetClassWithTypeID(SSLContextGetTypeID());
	if (found != PLACES || !k || !k->name || strcmp(k->name, "SSLContext") || !k->finalize) return;
	apples_end = k->finalize;
	k->finalize = context_end;
	for (unsigned q = 0; q < PLACES; ++q) *slot[q] = places[q].new;
}
#endif
