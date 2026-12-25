#ifndef HD2S_FLICKER_H
#define HD2S_FLICKER_H
#include "leo_smi.h"
/* what the note below the switch adds; FLICKER_S_NONE = nothing */
enum { FLICKER_S_NONE, FLICKER_S_NEEDS_PICTURE, FLICKER_S_IN_USE, FLICKER_S_NOT_NOW, FLICKER_S_FAILED };
int hd2s_flicker_says(const struct leo_smi_state *s);
/* can the switch be used? Off is always possible */
int hd2s_flicker_ready(const struct leo_smi_state *s);
#endif
