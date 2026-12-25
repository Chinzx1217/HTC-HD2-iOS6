#include "choose.h"
#include <stddef.h>

int leo_place_usable(const LeoPlace *p, double now) {
    /* written so that "not a number" fails every line */
    if (!p || !(p->latitude >= -90 && p->latitude <= 90) || !(p->longitude >= -180 && p->longitude <= 180)) return 0;
    if (p->latitude == 0 && p->longitude == 0) return 0;            /* an empty record, not a town */
    if (!(p->accuracy >= 0 && p->accuracy <= LEO_COARSEST)) return 0;
    return p->time > 0 && now - p->time <= LEO_OLDEST && p->time - now <= LEO_CLOCK;
}

const LeoPlace *leo_place_choose(const LeoPlace *a, const LeoPlace *b, double now, int services, int status) {
    if (!services || status != LEO_ALLOWED) return NULL;
    if (!leo_place_usable(a, now)) a = NULL;
    if (!leo_place_usable(b, now)) b = NULL;
    return !a ? b : !b ? a : b->time > a->time ? b : a;
}

static double hundredth(double x) {
    long n = (long)(x * 100 + (x < 0 ? -0.5 : 0.5));
    return n / 100.0;
}

LeoPlace leo_place_rounded(LeoPlace p) {
    p.latitude = hundredth(p.latitude);
    p.longitude = hundredth(p.longitude);
    if (p.accuracy >= 0 && p.accuracy < 1000) p.accuracy = 1000;    /* it is not better than that any more */
    return p;
}

int leo_place_forget(int services, int status) {
    return services && (status == 1 || status == 2);                /* restricted, denied */
}
