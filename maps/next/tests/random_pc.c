/* CommonCrypto's generator, for the tests on the PC */
#include <stdio.h>
const void *kCCRandomDefault = 0;
int CCRandomCopyBytes(const void *g, void *b, size_t n) {
	FILE *f = fopen("/dev/urandom", "rb");
	int r = !f || fread(b, 1, n, f) != n;
	if (f) fclose(f);
	return r;
}
