/* The switches of Settings > HTC HD2 > Extras. The same file is used by the page and by extras.c in SpringBoard.
 * Domain org.htcleo.hd2settings, all numbers. After a change the page writes the domain and posts EXTRAS_CHANGED (notify_post);
 * SpringBoard follows at once, no restart. EXTRAS_READY has the notify state EXTRAS_VERSION while the library knows them:
 * without it the page must not show the rows. */
#ifndef EXTRAS_CHOICE_H
#define EXTRAS_CHOICE_H
#define EXTRAS_CHANGED "org.htcleo.hd2settings.extras"
#define EXTRAS_READY "org.htcleo.hd2settings.extrasready"
enum { EXTRAS_VERSION = 5, EXTRAS_HELD = 0x100 };       /* state & 0xff = version, 2 = knows the four switches of the bar and PAGES_ up to the end, 3 = and BarSpeed and the dock that fills itself, 4 = and HideApps, 5 = and LockLyrics; EXTRAS_HELD: SpringBoard crashed, this start runs without them */
#define X_SECONDS "BarSeconds"  /* 0 1, not there = 0: seconds in the clock of the status bar */
#define X_BAR "BarFull"         /* 0 1, of version 1, nobody writes it any more: only the answer for each of the next four that is not there */
#define X_NAME "BarName"        /* 0 1, not there = BarFull: name of the Wi-Fi in the place of the SIM text while it is connected */
#define X_SIGNAL "BarSignal"    /* 0 1, not there = BarFull: its strength as a number in the place of the Wi-Fi sign */
#define X_WEATHER "BarWeather"  /* 0 1, not there = BarFull: degrees and sky right of the clock, left of the percent */
#define X_PERCENT "BarPercent"  /* 0 1, not there = BarFull: battery percent, also when it is off in Settings > General > Usage */
#define X_SPEED "BarSpeed"      /* 0 1, not there = 0: bytes coming in, KB or MB in a second, behind the name of the Wi-Fi or of the operator */
#define X_DOCK "DockFive"       /* 0 1, not there = 0: five icons in the dock. From version 3 on they are put there when it is switched on, and the old dock comes back when it is switched off */
#define X_HIDE "HideApps"       /* 0 1, not there = 0: the X of the home screen also for the apps of the system; it hides them (uninstall.c) */
#define X_HIDDEN "HiddenApps"   /* dictionary, identifier of a hidden app -> its name; taking an entry out brings the app back */
#define X_LYRICS "LockLyrics"   /* 0 1, not there = 0: the line of the song that plays, above the slider of the lock screen */
#define X_PAGES "PageEffect"    /* PAGES_..., not there = 0 */
#define X_SHAPE "SquareIcons"   /* 0 1, not there = 1 (a repair, owner 28 Dec): icons in the right shape on the 480x800 screen; read when SpringBoard starts */
/* the first five as in version 1. From PAGES_POP on every icon moves by itself */
enum { PAGES_NONE, PAGES_FLIP, PAGES_CUBE, PAGES_CARDS, PAGES_SHRINK, PAGES_CUBE_IN, PAGES_FADE, PAGES_SPIN, PAGES_ROLL, PAGES_FAN, PAGES_DOOR,
       PAGES_TUMBLE, PAGES_UP, PAGES_BACK, PAGES_POP, PAGES_VORTEX, PAGES_SCATTER, PAGES_WAVE, PAGES_WHEELS, PAGES_RAIN, PAGES_END };
#endif
