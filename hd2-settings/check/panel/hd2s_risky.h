/* The risky switches on the page, without UIKit: tested on the PC. Own code. */
#ifndef HD2S_RISKY_H
#define HD2S_RISKY_H
#include "leo_hd2.h"
#include "leo_test.h"
#include "leo_check.h"
#include "leo_clean.h"
/* asked = number * 16 + level in the page's file. A wish that was not carried out yet counts, else what the kernel does now */
unsigned hd2s_risky(long long asked, unsigned key, const struct leo_hd2_state *s, const struct leo_test_state *t, const struct leo_check_state *c);
/* key of the text that says why something was turned off at this start; 0 = nothing to say. All but WHY_NO_RECORD have one %@ */
const char *hd2s_why(unsigned note);
/* 1 = this notice was not shown yet; shown = the number of the last one, < 0 = none */
int hd2s_news(unsigned note, long long shown);
#endif
