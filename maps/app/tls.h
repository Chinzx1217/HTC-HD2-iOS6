/* tls: the only place that knows the TLS library. One of
 *   tls_none.c      no library: https fails with "no TLS", http works (emulator)
 *   tls_<name>.c    the library W\web\NOTES.txt names, on the phone
 *   tests/tls_pc.c  OpenSSL, for the PC tests of http.c
 * The certificate and the name in it are always checked; there is no switch to leave that out. */
#ifndef TLS_H
#define TLS_H

typedef struct tls tls;
enum { TLS_BROKEN = -1, TLS_LATE = -2, TLS_MISSING = -4, TLS_DISTRUST = -5 };

int tls_here(void);                                         /* 1: https is possible */
/* FD is connected and does not block. NULL: *WHY as above. *STOP ends every call within a quarter of a second. */
tls *tls_open(int fd, const char *host, double until, volatile int *stop, int *why);
int tls_read(tls *t, char *to, int n, double until, volatile int *stop);        /* bytes, 0 = the end, or < 0 */
int tls_write(tls *t, const char *from, int n, double until, volatile int *stop);   /* 0 = all of it is sent */
void tls_close(tls *t);                                     /* leaves FD open */
double wall(void);                                          /* http.c */
int wait_fd(int fd, int out, double until, volatile int *stop);     /* http.c: 0 = ready, TLS_LATE, TLS_BROKEN = stopped */
#endif
