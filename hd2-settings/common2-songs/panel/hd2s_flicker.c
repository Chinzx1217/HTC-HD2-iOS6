#include "hd2s_flicker.h"

int hd2s_flicker_ready(const struct leo_smi_state *s)
{
	return s->have && (s->wanted || (s->mode == 2 && s->last_result != LEO_SMI_BAD_MEMORY));
}

int hd2s_flicker_says(const struct leo_smi_state *s)
{
	if (s->in_use) return FLICKER_S_IN_USE;
	if (s->last_result == LEO_SMI_BAD_MEMORY) return FLICKER_S_FAILED;      /* the kernel tries it once in a start */
	if (s->mode != 2) return FLICKER_S_NEEDS_PICTURE;
	return s->last_result == LEO_SMI_NOT_NOW ? FLICKER_S_NOT_NOW : FLICKER_S_NONE;      /* wanted is 0 again after both */
}
