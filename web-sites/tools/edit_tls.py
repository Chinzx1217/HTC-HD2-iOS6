"""edit_tls.py   web-speed\\tls\\leotls.c (on the phone, 301ABF60) + the roots -> web-sites\\tls\\leotls.c; the same for the PC test's stand-ins"""
from pathlib import Path

W = Path(__file__).resolve().parents[2]
HERE = W / 'web-sites'


def edit(src, dst, places):
    t = src.read_text(encoding='utf-8')
    for old, new in places:
        assert t.count(old) == 1, (t.count(old), old)
        t = t.replace(old, new)
    dst.parent.mkdir(parents=True, exist_ok=True)
    dst.write_text(t, encoding='utf-8', newline='\n')


ROOTS = r'''/* ---- roots that are newer than iOS 6 ----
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
'''

if __name__ == '__main__':
    edit(W / 'web-speed/tls/leotls.c', HERE / 'tls/leotls.c', [
        ('static int make_trust(Shadow *s)\n', ROOTS + 'static int make_trust(Shadow *s)\n'),
        ('	CFRelease(policy);\n	return e ? BAD_CHAIN : OK;\n', '	CFRelease(policy);\n	return e ? BAD_CHAIN : add_roots(s);\n')])
    edit(W / 'web/test/fake_ios.h', HERE / 'test/fake_ios.h', [
        ('typedef struct Fake { int count, kind; void *a, *b; size_t size; } Fake;', 'typedef struct Fake { int count, kind; void *a, *b, *more; size_t size; } Fake;'),
        ('if (f->kind == 7) { CFRelease(f->a);', 'if (f->kind == 7) { if (f->more) CFRelease(f->more); CFRelease(f->a);'),
        ('static inline OSStatus SecTrustEvaluate(', '''static inline CFDataRef SecCertificateCopyData(SecCertificateRef c) { return fake(2, copy_of(c->a, c->size), c->size); }
static inline const unsigned char *CFDataGetBytePtr(CFDataRef d) { return d->a; }
static inline CFIndex CFDataGetLength(CFDataRef d) { return (CFIndex)d->size; }
static inline OSStatus SecTrustSetAnchorCertificates(SecTrustRef t, CFArrayRef a) { t->more = CFRetain(a); return 0; }
static inline OSStatus SecTrustSetAnchorCertificatesOnly(SecTrustRef t, Boolean only) { (void)t; return only; }
static inline OSStatus SecTrustEvaluate('''),
        ('	if (!flags) (void)mbedtls_x509_crt_verify(&c, &fake_roots, 0, p->a, &flags, 0, 0);\n',
         '''	if (!flags) (void)mbedtls_x509_crt_verify(&c, &fake_roots, 0, p->a, &flags, 0, 0);
	if (flags && t->more) {                         /* once more with the added anchors */
		mbedtls_x509_crt more;
		Fake *m = t->more;
		mbedtls_x509_crt_init(&more);
		flags = 0;
		for (size_t i = 0; i < m->size; ++i) { Fake *d = ((Fake **)m->a)[i]; if (mbedtls_x509_crt_parse_der(&more, d->a, d->size)) flags = 1; }
		if (!flags) (void)mbedtls_x509_crt_verify(&c, &more, 0, p->a, &flags, 0, 0);
		mbedtls_x509_crt_free(&more);
	}
''')])
    edit(W / 'web-speed/test/test_host.c', HERE / 'test/test_host.c', [       # some roots of 2012 are too old for Mbed TLS
        ('mbedtls_x509_crt_parse_file(&fake_roots, argv[1]))', 'mbedtls_x509_crt_parse_file(&fake_roots, argv[1]) < 0)')])
    b = (W / 'web-speed/tools/build_dylib.py').read_text(encoding='utf-8').replace('web-speed\\\\', 'web-sites\\\\')
    (HERE / 'tools/build_dylib.py').write_text(b, encoding='utf-8', newline='\n')
