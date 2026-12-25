/* What Mbed TLS asks of the system, for iOS 6.1. */
#include <stddef.h>
#include <sys/time.h>
#include "mbedtls/build_info.h"
#include "mbedtls/platform_time.h"
#include "mbedtls/entropy.h"

extern int CCRandomCopyBytes(const void *generator, void *bytes, size_t count);     /* CommonCrypto, in iOS 6 */
extern const void *kCCRandomDefault;
int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen);

int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
	(void)data;
	*olen = 0;
	if (CCRandomCopyBytes(kCCRandomDefault, output, len))
		return MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
	*olen = len;
	return 0;
}

/* only used for the age of session tickets */
mbedtls_ms_time_t mbedtls_ms_time(void)
{
	struct timeval t;
	(void)gettimeofday(&t, 0);
	return (mbedtls_ms_time_t)t.tv_sec * 1000 + t.tv_usec / 1000;
}
