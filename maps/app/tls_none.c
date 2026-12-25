/* tls_none.c: stands in until the TLS library is chosen (tls.h) */
#include "tls.h"
#include <stddef.h>

int tls_here(void) { return 0; }
tls *tls_open(int fd, const char *host, double until, volatile int *stop, int *why) { *why = TLS_MISSING; return NULL; }
int tls_read(tls *t, char *to, int n, double until, volatile int *stop) { return TLS_MISSING; }
int tls_write(tls *t, const char *from, int n, double until, volatile int *stop) { return TLS_MISSING; }
void tls_close(tls *t) {}
