/* The island: what goes on right now, in a black shape at the upper edge (island.c in SpringBoard, islandapp.c in the apps).
 * The switch is in the domain of the other extras (extras_choice.h) and follows EXTRAS_CHANGED like them. */
#ifndef ISLAND_H
#define ISLAND_H
#define X_ISLAND "Island"               /* 0 1, not there = 0 */
#define X_ISLAND_ALWAYS "IslandAlways"  /* 0 1, not there = 1: a small black pill stands there also when nothing goes on */

/* its place: pixels of the 480x800 glass, in the middle of the width. The status bar leaves 128 to 192 of its 320 points free for the small one */
enum { ISLAND_TOP = 2, ISLAND_WIDE = 96,
       ISLAND_HIGH = 30 };              /* 18 points: as thick as it can be inside the bar (34 pixels), 2 above and 2 below. What stands in it follows */

/* notify state 1 while the switch is on: only then the apps say anything */
#define ISLAND_ON "org.htcleo.island"
/* notify state, from the app in front: its process id << 8 | BAR_... SpringBoard itself hears of this only when an app is left */
#define ISLAND_BAR "org.htcleo.island.bar"
enum { BAR_HIDDEN = 1, BAR_TURNED = 2 };

/* leo-back.dylib, once in every app with a UIApplication: hooks one method, listens to two messages of the app itself. No timer */
void island_app_start(void);
#endif
