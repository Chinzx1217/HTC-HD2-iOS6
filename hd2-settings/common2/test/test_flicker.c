#include <stdio.h>
#include "hd2s_flicker.h"
#include "hd2s_keep.h"
static int fails;
static void is(unsigned wanted, unsigned in_use, int result, unsigned mode, int says, int ready)
{
	struct leo_smi_state s = { LEO_SMI_VERSION, 1, wanted, in_use, result, mode };
	if (hd2s_flicker_says(&s) != says || !!hd2s_flicker_ready(&s) != ready) { printf("FAILED %u %u %d %u\n", wanted, in_use, result, mode); ++fails; }
}
int main(void)
{
	struct leo_smi_state none = { 0, 0, 0, 0, 0, 0 };
	if (hd2s_flicker_ready(&none)) { puts("FAILED none"); ++fails; }
	is(0, 0, 0, 2, FLICKER_S_NONE, 1);
	is(1, 1, 0, 2, FLICKER_S_IN_USE, 1);
	is(0, 0, -3, 2, FLICKER_S_NOT_NOW, 1);
	is(0, 0, -3, 0, FLICKER_S_NEEDS_PICTURE, 0);
	is(1, 0, 0, 2, FLICKER_S_NONE, 1);                    /* just being switched on */
	is(1, 0, 0, 0, FLICKER_S_NEEDS_PICTURE, 1);           /* Faster Picture was switched off meanwhile: off is still possible */
	is(0, 0, 0, 0, FLICKER_S_NEEDS_PICTURE, 0);
	is(0, 0, 0, 1, FLICKER_S_NEEDS_PICTURE, 0);
	is(1, 0, -4, 2, FLICKER_S_FAILED, 1);
	is(0, 0, -4, 2, FLICKER_S_FAILED, 0);
	if (sizeof(struct leo_smi_set) != 8 || sizeof(struct leo_smi_state) != 24) { puts("FAILED sizes"); ++fails; }
	if (HD2S_KEEP_FLICKER || HD2S_KEEP_CAMERA) puts("NOTE: something is kept over a restart");
	puts(fails ? "FAILED" : "flicker row: PASSED");
	return fails != 0;
}
