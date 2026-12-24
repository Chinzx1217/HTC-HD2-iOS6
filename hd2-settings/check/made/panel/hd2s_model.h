/* What the page "HTC HD2" says, without UIKit: tested on the PC (test\test_page.c). Own code. */
#ifndef HD2S_MODEL_H
#define HD2S_MODEL_H
#include "leo_hd2.h"
/* the line under the GPU switches, a key of HD2Settings.strings. supported = the kernel has kern.leohd2; wanted = the switch */
const char *hd2s_graphics_note(const struct leo_hd2_state *s, int supported, int wanted);
/* 1 = say that files from the computer are lost after a restart */
int hd2s_files_lost(const struct leo_hd2_state *s, int supported);
/* key of the text for the renderer that draws now */
const char *hd2s_renderer(const struct leo_hd2_state *s, int supported);
/* "Darwin Kernel Version 13.0.0: 24 Dec 2026 10:51:14; ..." -> "24 Dec 2026 10:51"; 0 = another form, out is empty */
int hd2s_kernel(const char *version, char *out, unsigned size);
#endif
