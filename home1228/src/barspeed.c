/* Network Speed in the status bar. See barspeed.h.
 * Number: bytes in and out together, by the counters of the kernel, of the Wi-Fi or else of the mobile network, between two looks.
 * UIKit places this item left, behind the Wi-Fi sign; on the right when there is no room.
 * A program without this library draws a black square of 10 points there (the colour of an unknown number), on the black bar nothing.
 * Main thread only. */
#include <CoreFoundation/CoreFoundation.h>
#include <objc/message.h>
#include <stdio.h>
#include "barsigns.h"
#include "barspeed.h"

/* the word: MARK, how to write it, the number */
enum { AT_WORD = 0x6a4, MARK = 0x53000000, MARK_OF = (int)0xff000000, KB = 0, MB = 1 << 16, MB_TENTHS = 2 << 16, HOW = 0xff0000, COUNT_OF = 0xffff };

#ifndef BAR_DRAW_ONLY
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/socket.h>
static int word;                                        /* 0 = no network */

static int word_of(double bytes)
{
    double k = bytes / 1024, m = k / 1024;

    if (k < 999.5)
        return MARK | KB | (int)(k + 0.5);
    return m < 9.95 ? MARK | MB_TENTHS | (int)(m * 10 + 0.5) : MARK | MB | (int)(m + 0.5);
}

int bar_speed_count(void)
{
    static unsigned last;                               /* 32 bits like the counters: starting again at 0 does no harm */
    static char last_if[IFNAMSIZ];
    static double then;
    struct ifaddrs *all, *i, *best = 0;
    double now = CFAbsoluteTimeGetCurrent(), gone = now - then;
    int was = word;

    if (getifaddrs(&all))
        return 0;
    for (i = all; i; i = i->ifa_next)
        if (i->ifa_addr && i->ifa_addr->sa_family == AF_LINK && i->ifa_data && (i->ifa_flags & (IFF_UP | IFF_RUNNING)) == (IFF_UP | IFF_RUNNING) &&
            (!strcmp(i->ifa_name, "en0") || (!best && !strcmp(i->ifa_name, "pdp_ip0"))))
            best = i;
    if (!best) {
        word = 0;
        last_if[0] = 0;
    } else {
        const struct if_data *d = best->ifa_data;
        unsigned sum = d->ifi_ibytes + d->ifi_obytes;
        int same = !strcmp(last_if, best->ifa_name);

        if (!same || gone < 0 || gone > 0.5) {          /* two looks at once: the number stays */
            double bytes = same && gone > 0.5 && gone < 600 ? (sum - last) / gone : 0;

            word = word_of(bytes < 40e6 ? bytes : 0);   /* more than the radio can do: the driver started again and counts from 0 */
            (void)strlcpy(last_if, best->ifa_name, sizeof last_if);
            last = sum;
            then = now;
        }
    }
    freeifaddrs(all);
    return word != was;
}

int bar_speed_word(void) { return word; }

int bar_speed_fill(char *block)
{
    if (!word)
        return 0;
    block[BAR_SPEED_ITEM] = 1;
    memcpy(block + AT_WORD, &word, sizeof word);
    return 1;
}
#endif

/* ---- the picture: pixels of the glass, 31.5 x 33.3 ---- */
struct sign { int word, style; };

/* Helvetica Bold in 1/1000 */
static int unit_of(char t) { return t == '.' || t == '/' ? 278 : t == 'M' ? 833 : t == 'K' || t == 'B' ? 722 : 556; }
static void row(CGContextRef c, const char *t, int rows, int base)
{
    float w = bar_letters(0, 0, 0, 0, rows, t, unit_of);

    (void)bar_letters(c, "Helvetica-Bold", bar_whole((BAR_SPEED_WIDE * 1.5f - w) / 2), base, rows, t, unit_of);
}

void bar_speed_draw(CGContextRef c, int w, int style)
{
    int n = w & COUNT_OF, how = w & HOW;
    char t[12];

    if (how == MB_TENTHS)
        (void)snprintf(t, sizeof t, "%d.%d", n / 10, n % 10);
    else
        (void)snprintf(t, sizeof t, "%d", n);
    bar_cg.save(c);
    if (style == 3)                                     /* a clear or coloured bar, like UIKit's WhiteOnBlackShadow */
        bar_cg.shadow(c, CGSizeMake(0, -0.35f), 0.8f);
    bar_cg.color(c, 1, 1, 1, 1);
    row(c, t, 7, 9);
    row(c, how == KB ? "KB/s" : "MB/s", 5, 3);
    bar_cg.restore(c);
}

static void draw(CGContextRef c, const void *what)
{
    const struct sign *s = what;

    bar_speed_draw(c, s->word, s->style);
}

/* the types are compared with the phone's UIKit when this is built */
static const struct { char kind; const char *cls, *sel, *types; } asked[] = {
    { '-', "UIStatusBarThermalColorItemView", "contentsImageForStyle:", "@12@0:4i8" },
};
static IMP apple_sign;
static ptrdiff_t at_word;

static id sign(id self, SEL name, int style)
{
    struct sign s = { *(int *)(void *)((char *)self + at_word), style };
    id picture = (s.word & MARK_OF) == MARK ? bar_picture(BAR_SPEED_WIDE, draw, &s) : 0;

    return picture ? picture : ((id (*)(id, SEL, int))apple_sign)(self, name, style);
}

void bar_speed_start(void)
{
    static int done;
    Class k = (Class)objc_getClass(asked[0].cls);
    Ivar v = k ? class_getInstanceVariable(k, "_thermalColor") : 0;

    if (done++ || !v)
        return;                                         /* a program without a bar too */
    at_word = ivar_getOffset(v);
    (void)bar_hook(asked[0].cls, asked[0].sel, asked[0].types, (IMP)sign, &apple_sign);
}
