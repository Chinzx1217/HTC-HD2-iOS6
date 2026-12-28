/* The app switcher with previews (switcher.c in SpringBoard). The choice is in the domain of the other extras and follows EXTRAS_CHANGED like them. */
#ifndef SWITCHER_H
#define SWITCHER_H
#define X_SWITCHER "AppSwitcher"        /* SWITCHER_..., not there = 0 */
enum { SWITCHER_ORIGINAL, SWITCHER_PREVIEWS };
extern int switcher_ready(void);       /* 1 = bit 0x400 of EXTRAS_READY may be set: the row in Settings works */
#endif
