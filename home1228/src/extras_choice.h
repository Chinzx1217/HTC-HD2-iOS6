/* The switches of Settings > HTC HD2 > Extras. The same file is used by the page and by extras.c in SpringBoard.
 * Domain org.htcleo.hd2settings, all numbers. After a change the page writes the domain and posts EXTRAS_CHANGED (notify_post);
 * SpringBoard follows at once, no restart. EXTRAS_READY has the notify state EXTRAS_VERSION while the library knows them:
 * without it the page must not show the rows. */
#ifndef EXTRAS_CHOICE_H
#define EXTRAS_CHOICE_H
#define EXTRAS_CHANGED "org.htcleo.hd2settings.extras"
#define EXTRAS_READY "org.htcleo.hd2settings.extrasready"
enum { EXTRAS_VERSION = 1, EXTRAS_HELD = 0x100 };       /* state & 0xff = version; EXTRAS_HELD: SpringBoard crashed, this start runs without them */
#define X_SECONDS "BarSeconds"  /* 0 1, not there = 0: seconds in the clock of the status bar */
#define X_BAR "BarFull"         /* 0 1, not there = 0: Wi-Fi name, signal number, weather, battery percent */
#define X_DOCK "DockFive"       /* 0 1, not there = 0: room for five icons in the dock */
#define X_PAGES "PageEffect"    /* PAGES_..., not there = 0 */
#define X_SHAPE "SquareIcons"   /* 0 1, not there = 1 (a repair, owner 28 Dec): icons in the right shape on the 480x800 screen; read when SpringBoard starts */
enum { PAGES_NONE, PAGES_FLIP, PAGES_CUBE, PAGES_CARDS, PAGES_SHRINK, PAGES_END };
#endif
