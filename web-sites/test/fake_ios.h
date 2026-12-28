/* The few parts of CoreFoundation and Security that leotls.c uses, for the test on the PC. Certificates are checked for real, by Mbed TLS with
 * Mozilla's list; Apple's Secure Transport is a stand-in that always says -1 (a connection must not come there). */
#ifndef FAKE_IOS_H
#define FAKE_IOS_H
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "mbedtls/x509_crt.h"
typedef int OSStatus;
typedef unsigned char Boolean;
typedef long CFIndex;
typedef struct Fake { int count, kind; void *a, *b, *more; size_t size; } Fake;       /* kinds: 1 context 2 data 3 certificate 4 array 5 string 6 policy 7 trust */
typedef Fake *SSLContextRef, *CFArrayRef, *CFMutableArrayRef, *CFDataRef, *SecCertificateRef, *SecTrustRef, *SecPolicyRef, *CFStringRef;
typedef const void *SSLConnectionRef;
typedef OSStatus (*SSLReadFunc)(SSLConnectionRef, void *, size_t *);
typedef OSStatus (*SSLWriteFunc)(SSLConnectionRef, const void *, size_t *);
typedef int SSLProtocol, SSLSessionOption, SSLSessionState;
typedef unsigned SecTrustResultType;
enum { kSSLSessionOptionBreakOnServerAuth, kSSLIdle = 0, kSSLHandshake, kSSLConnected, kSSLClosed, kSSLAborted,
	kSecTrustResultInvalid = 0, kSecTrustResultProceed = 1, kSecTrustResultUnspecified = 4, kSecTrustResultRecoverableTrustFailure = 5, kCFStringEncodingUTF8 = 1 };
extern int kCFTypeArrayCallBacks, fakes, fake_top;
extern char fake_host[256], fake_id[300];
extern mbedtls_x509_crt fake_roots;
static inline Fake *fake(int kind, void *a, size_t size) { Fake *f = calloc(1, sizeof *f); f->count = 1; f->kind = kind; f->a = a; f->size = size; __atomic_add_fetch(&fakes, 1, 5); return f; }
static inline void *CFRetain(void *p) { ++((Fake *)p)->count; return p; }
static inline void CFRelease(void *p)
{
	Fake *f = p;
	if (--f->count) return;
	if (f->kind == 4) for (size_t i = 0; i < f->size; ++i) CFRelease(((Fake **)f->a)[i]);
	if (f->kind == 7) { if (f->more) CFRelease(f->more); CFRelease(f->a); CFRelease(f->b); } else if (f->kind != 1) free(f->a);
	free(f);
	__atomic_sub_fetch(&fakes, 1, 5);
}
static inline void *copy_of(const void *p, size_t n) { void *q = malloc(n + 1); memcpy(q, p, n); ((char *)q)[n] = 0; return q; }
static inline CFDataRef CFDataCreate(void *x, const unsigned char *p, CFIndex n) { (void)x; return fake(2, copy_of(p, (size_t)n), (size_t)n); }
static inline SecCertificateRef SecCertificateCreateWithData(void *x, CFDataRef d) { (void)x; return fake(3, copy_of(d->a, d->size), d->size); }
static inline CFMutableArrayRef CFArrayCreateMutable(void *x, CFIndex n, const int *c) { (void)x, (void)n, (void)c; return fake(4, calloc(40, sizeof(void *)), 0); }
static inline void CFArrayAppendValue(CFMutableArrayRef a, void *v) { ((void **)a->a)[a->size++] = CFRetain(v); }
static inline const void *CFArrayGetValueAtIndex(CFArrayRef a, CFIndex i) { return ((void **)a->a)[i]; }
static inline Boolean CFEqual(const void *a, const void *b) { const Fake *x = a, *y = b; return x->size == y->size && !memcmp(x->a, y->a, x->size); }
static inline CFIndex CFArrayGetCount(CFArrayRef a) { return (CFIndex)a->size; }
static inline CFStringRef CFStringCreateWithCString(void *x, const char *s, int e) { (void)x, (void)e; return fake(5, copy_of(s, strlen(s)), strlen(s)); }
static inline SecPolicyRef SecPolicyCreateSSL(Boolean s, CFStringRef h) { (void)s; return fake(6, h ? copy_of(h->a, h->size) : 0, 0); }
static inline OSStatus SecTrustCreateWithCertificates(void *c, SecPolicyRef p, SecTrustRef *t) { *t = fake(7, CFRetain(c), 0); (*t)->b = CFRetain(p); return 0; }
static inline CFDataRef SecCertificateCopyData(SecCertificateRef c) { return fake(2, copy_of(c->a, c->size), c->size); }
static inline const unsigned char *CFDataGetBytePtr(CFDataRef d) { return d->a; }
static inline CFIndex CFDataGetLength(CFDataRef d) { return (CFIndex)d->size; }
static inline OSStatus SecTrustSetAnchorCertificates(SecTrustRef t, CFArrayRef a) { t->more = CFRetain(a); return 0; }
static inline OSStatus SecTrustSetAnchorCertificatesOnly(SecTrustRef t, Boolean only) { (void)t; return only; }
static inline OSStatus SecTrustEvaluate(SecTrustRef t, SecTrustResultType *r)
{
	mbedtls_x509_crt c;
	uint32_t flags = 0;
	Fake *a = t->a, *p = t->b;
	mbedtls_x509_crt_init(&c);
	for (size_t i = 0; i < a->size; ++i) { Fake *d = ((Fake **)a->a)[i]; if (mbedtls_x509_crt_parse_der(&c, d->a, d->size)) flags = 1; }
	if (!flags) (void)mbedtls_x509_crt_verify(&c, &fake_roots, 0, p->a, &flags, 0, 0);
	if (flags && t->more) {                         /* once more with the added anchors */
		mbedtls_x509_crt more;
		Fake *m = t->more;
		mbedtls_x509_crt_init(&more);
		flags = 0;
		for (size_t i = 0; i < m->size; ++i) { Fake *d = ((Fake **)m->a)[i]; if (mbedtls_x509_crt_parse_der(&more, d->a, d->size)) flags = 1; }
		if (!flags) (void)mbedtls_x509_crt_verify(&c, &more, 0, p->a, &flags, 0, 0);
		mbedtls_x509_crt_free(&more);
	}
	mbedtls_x509_crt_free(&c);
	*r = flags ? kSecTrustResultRecoverableTrustFailure : kSecTrustResultUnspecified;
	return 0;
}
static inline OSStatus _SSLNewContext(Boolean s, SSLContextRef *c) { (void)s; *c = fake(1, 0, 0); return 0; }
static inline OSStatus SSLSetIOFuncs(SSLContextRef c, SSLReadFunc r, SSLWriteFunc w) { (void)c, (void)r, (void)w; return 0; }
static inline OSStatus SSLSetConnection(SSLContextRef c, SSLConnectionRef x) { (void)c, (void)x; return 0; }
static inline OSStatus SSLSetSessionOption(SSLContextRef c, int o, Boolean v) { (void)c, (void)o, (void)v; return 0; }
static inline OSStatus SSLGetProtocolVersionMax(SSLContextRef c, SSLProtocol *v) { (void)c; *v = fake_top; return 0; }
static inline OSStatus SSLGetCertificate(SSLContextRef c, CFArrayRef *a) { (void)c; *a = 0; return 0; }
static inline OSStatus SSLGetPeerDomainName(SSLContextRef c, char *h, size_t *n) { (void)c; *n = strlen(fake_host); memcpy(h, fake_host, *n); return 0; }
static inline OSStatus SSLGetPeerID(SSLContextRef c, const void **p, size_t *n) { (void)c; *p = fake_id; *n = strlen(fake_id); return 0; }
#define NOT_HERE(name, ...) static inline OSStatus name(SSLContextRef c, ##__VA_ARGS__) { (void)c; return -1; }
NOT_HERE(SSLHandshake) NOT_HERE(SSLClose)
static inline OSStatus SSLRead(SSLContextRef c, void *d, size_t n, size_t *g) { (void)c, (void)d, (void)n; *g = 0; return -1; }
static inline OSStatus SSLWrite(SSLContextRef c, const void *d, size_t n, size_t *g) { (void)c, (void)d, (void)n; *g = 0; return -1; }
static inline OSStatus SSLCopyPeerTrust(SSLContextRef c, SecTrustRef *t) { (void)c, (void)t; return -1; }
static inline OSStatus _SSLCopyPeerCertificates(SSLContextRef c, CFArrayRef *t) { (void)c, (void)t; return -1; }
static inline OSStatus SSLGetSessionState(SSLContextRef c, SSLSessionState *t) { (void)c; *t = 0; return 0; }
static inline OSStatus SSLGetNegotiatedProtocolVersion(SSLContextRef c, SSLProtocol *t) { (void)c; *t = 0; return 0; }
#define SWITCH(name) static inline OSStatus name(SSLContextRef c, Boolean on) { (void)c, (void)on; return 0; }
SWITCH(_SSLSetEnableCertVerify) SWITCH(_SSLSetAllowsExpiredCerts) SWITCH(_SSLSetAllowsExpiredRoots) SWITCH(_SSLSetAllowsAnyRoot) SWITCH(SSLSetAllowAnonymousCiphers)
#endif
