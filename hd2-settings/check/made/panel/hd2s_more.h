/* What the newer rows of the page "HTC HD2" show and write, without UIKit: tested on the PC (test\test_page.c). Own code. */
#ifndef HD2S_MORE_H
#define HD2S_MORE_H
#include "leo_hd2.h"
#include "leo_test.h"
#include "leo_keys.h"
#include "leo_keyvib.h"

/* A test feature is written as number * 16 + level. What was asked and not carried out yet counts, else what the kernel says. */
unsigned hd2s_level(long long asked, const struct leo_test_state *t, unsigned key);
/* number * 16 + level for the next change; asked = what the file has now. 0 = the numbers are used up */
unsigned hd2s_ask(const long long *asked, unsigned count, const struct leo_test_state *t, unsigned level);
/* adds the switch that is in kern.leohd2 to the state of the others */
void hd2s_picture(struct leo_test_state *t, const struct leo_hd2_state *s, int supported);
/* text under the USB switch */
const char *hd2s_usb_note(const struct leo_test_state *t);
/* the axis map of the compass that shows 90 degrees less, 0 = not a map */
unsigned hd2s_turn(unsigned map);
#endif
