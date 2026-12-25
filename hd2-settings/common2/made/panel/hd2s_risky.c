#include "hd2s_risky.h"

unsigned hd2s_risky(long long asked, unsigned key, const struct leo_hd2_state *s, const struct leo_test_state *t, const struct leo_check_state *c)
{
	if (asked > 0 && asked >> 4 <= LEO_T_SEEN_MAX && (unsigned)(asked >> 4) > t->seen && (unsigned)(asked & 15) <= leo_risky_max(key)) return (unsigned)(asked & 15);
	switch (key) {
	case LEO_R_GPU: return s->gpu != LEO_GL_OFF;
	case LEO_R_SPEED: return s->on >> LEO_HD2_SPEED & 1;
	case LEO_T_PICTURE: return s->on >> LEO_HD2_PICTURE & 1;
	case LEO_R_TOUCH: return c->touch != 0;
	}
	return key < LEO_T_END ? leo_test_level(t->level, key) : 0;
}

const char *hd2s_why(unsigned note)
{
	unsigned why = leo_note_why(note);
	if (why == LEO_WHY_NO_RECORD) return "WHY_NO_RECORD";
	if (!leo_note_lost(note)) return 0;
	return why == LEO_WHY_CRASH ? "WHY_CRASH" : why == LEO_WHY_CRASHES ? "WHY_CRASHES" : why == LEO_WHY_BOARD ? "WHY_BOARD" : 0;
}

int hd2s_news(unsigned note, long long shown)
{
	unsigned why = leo_note_why(note);
	return why != LEO_WHY_NO_RECORD && hd2s_why(note) && (long long)leo_note_number(note) != shown;
}
