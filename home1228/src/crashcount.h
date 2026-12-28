/* When does SpringBoard start without our extras? Only in a loop: LOOP crashes one after the other, each within GOOD_AFTER seconds of a start. One crash, or
 * several with a good time between them, changes nothing: what is on stays on (owner's rule). The settings are never touched.
 * Only counting, no iOS in it: home1228/lib9b/test/crashcount_test.c runs it on the PC. */
#ifndef CRASHCOUNT_H
#define CRASHCOUNT_H
enum { LOOP = 3, GOOD_AFTER = 120 };
/* what the file keeps: the kernel's number of crashes at the last start, quick ones in a row, 1 = that start has lived GOOD_AFTER seconds */
struct crash_note { unsigned seen, quick, good; };

/* at every start; now = the kernel's number since the phone was switched on. 1 = this start without extras, the next one with them again */
static int crash_start(struct crash_note *n, unsigned now)
{
    if (now < n->seen)                                  /* the phone was switched off meanwhile */
        n->seen = n->quick = n->good = 0;
    if (now == n->seen) {                               /* the first start, or a wanted end */
        if (n->good || !now)
            n->quick = 0;
    } else                                              /* the first of them ended a good time: that is not a quick one */
        n->quick = now - n->seen - (n->good ? 1 : 0) + (n->good ? 0 : n->quick);
    n->seen = now;
    n->good = 0;
    if (n->quick < LOOP)
        return 0;
    n->quick = 0;
    return 1;
}
#endif
