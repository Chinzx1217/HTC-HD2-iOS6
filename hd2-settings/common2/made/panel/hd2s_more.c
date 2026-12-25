#include "hd2s_more.h"

static int fair(long long asked) { return asked > 0 && asked >> 4 && asked >> 4 <= LEO_T_SEEN_MAX; }

unsigned hd2s_level(long long asked, const struct leo_test_state *t, unsigned key)
{
	if (fair(asked) && (unsigned)(asked >> 4) > t->seen && (unsigned)(asked & 15) <= leo_test_max(key)) return (unsigned)(asked & 15);
	return leo_test_level(t->level, key);
}

unsigned hd2s_ask(const long long *asked, unsigned count, const struct leo_test_state *t, unsigned level)
{
	unsigned last = t->seen, i;
	for (i = 0; i < count; ++i) if (fair(asked[i]) && (unsigned)(asked[i] >> 4) > last) last = (unsigned)(asked[i] >> 4);
	return last >= LEO_T_SEEN_MAX || level > 15 ? 0 : (last + 1) << 4 | level;
}

void hd2s_picture(struct leo_test_state *t, const struct leo_hd2_state *s, int supported)
{
	unsigned bit = 1u << LEO_T_PICTURE;
	t->have &= ~bit;
	t->level = leo_test_with(t->level, LEO_T_PICTURE, 0);
	if (!supported || !(s->have >> LEO_HD2_PICTURE & 1)) return;
	t->have |= bit;
	t->level = leo_test_with(t->level, LEO_T_PICTURE, s->on >> LEO_HD2_PICTURE & 1);
}

const char *hd2s_usb_note(const struct leo_test_state *t)
{
	if (t->usb == LEO_USB_NO_PC) return "USB_NO_PC";
	if (t->usb == LEO_USB_NO_MEMORY) return "USB_NO_MEMORY";
	return "USB_NOTE";
}

unsigned hd2s_turn(unsigned map)
{
	unsigned a = map / 100, b = map / 10 % 10, c = map % 10, x = (a - 1) % 3, y = (b - 1) % 3, z = (c - 1) % 3;
	if (map > 666 || a < 1 || a > 6 || b < 1 || b > 6 || c < 1 || c > 6 || x == y || y == z || x == z) return 0;
	return b * 100 + (a > 3 ? a - 3 : a + 3) * 10 + c;
}
