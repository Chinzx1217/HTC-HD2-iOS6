#include "hd2s_model.h"

const char *hd2s_graphics_note(const struct leo_hd2_state *s, int supported, int wanted)
{
	if (!supported) return "NOTE_NOT_THERE";
	if (s->forced == LEO_FORCED_ARGUMENT) return "NOTE_FORCED";
	if (!(s->have >> LEO_HD2_GPU & 1)) return "NOTE_NOT_THERE";
	if (!wanted || s->gpu) return "NOTE_NORMAL";
	/* wanted, but it does not draw: why? */
	switch (s->note) {
	case LEO_NOTE_AFTER_CRASH: return "NOTE_HELD";
	case LEO_NOTE_NO_RECORD: return "NOTE_NO_RECORD";
	case LEO_NOTE_FORCED: return "NOTE_FORCED";
	case LEO_NOTE_NOT_THERE: return "NOTE_NOT_THERE";
	case LEO_NOTE_STARTED: return s->gpu_backs ? "NOTE_WENT_BACK" : "NOTE_NORMAL";
	}
	return "NOTE_NORMAL";
}

int hd2s_files_lost(const struct leo_hd2_state *s, int supported)
{
	return supported && (s->flags & LEO_HD2_FILES_LOST);
}

const char *hd2s_renderer(const struct leo_hd2_state *s, int supported)
{
	return supported && s->gpu >= LEO_GL_DRAWS ? "BY_GPU" : "BY_CPU";
}

int hd2s_kernel(const char *version, char *out, unsigned size)
{
	const char *p = version, *end;
	unsigned n = 0;
	if (size) out[0] = 0;
	while (*p && *p != ':') ++p;
	if (p[0] != ':' || p[1] != ' ') return 0;
	p += 2;
	for (end = p; *end && *end != ';'; ++end) ;
	if (!*end || end - p < 12 || end - p > 24 || end[-3] != ':' || end[-6] != ':') return 0;
	end -= 3;                                              /* without the seconds */
	if ((unsigned)(end - p) >= size) return 0;
	while (p < end) out[n++] = *p++;
	out[n] = 0;
	return 1;
}
