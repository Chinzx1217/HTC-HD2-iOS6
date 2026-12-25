/* The mobile network in the status bar: bars, name of the network or "No SIM", and the E / 3G sign. Included by statusbar.c only.
 * There is one override for the whole bar, so this goes into the same message as the Wi-Fi icon. Without kern.leocell nothing is
 * added and the message is, byte for byte, what it was. Apple's CommCenter is not used. Own code.
 *
 * Places read from UIKit-2380.17: items 3 signal, 4 service, 5 data sign. u32 at 0x18: 4 signal bars, 8 service text, 0x80 kind of the
 * service (0 = text), 0x400 data sign. Values from 0x1c: +0x5c bars, +0x60 text (100 bytes, UTF-8), +0x5f0 kind, +0x5fc sign:
 * 0 = GPRS, 1 = EDGE, 2 = 3G. */
#include "leo_cell_abi.h"
enum { CELL_SAYS_PLANE = 16, CELL_OLD = 200 /* seconds without an answer of the modem */, CELL_WORDS = 5 };
enum { WORD_NO_SERVICE, WORD_SEARCHING, WORD_NO_SIM, WORD_LOCKED, WORD_INVALID };

/* the first three are Apple's own words from SpringBoard.strings */
static const char *cell_word(int which, const char *language)
{
	static const char *const words[4][CELL_WORDS] = {
		{ "No Service", "Searching…", "No SIM", "SIM Locked", "Invalid SIM" },
		{ "无服务", "正在搜索…", "无 SIM 卡", "SIM 卡已锁定", "无效的 SIM 卡" },
		{ "沒有服務", "正在搜尋⋯", "無 SIM 卡", "SIM 卡已鎖定", "無效的 SIM 卡" },
		{ "圏外", "検索中…", "SIMなし", "SIMがロック中", "無効なSIM" },
	};
	int l = 0;
	if (language[0] == 'j' && language[1] == 'a') l = 3;
	else if (language[0] == 'z' && language[1] == 'h') {
		l = 1;
		for (int i = 2; language[i]; ++i) if (language[i] == 'T' || (language[i] == 'H' && language[i + 1] == 'K') || (language[i] == 'H' && language[i + 1] == 'a' && language[i + 2] == 'n' && language[i + 3] == 't')) l = 2;
	}
	return words[l][which];
}
static int cell_there(unsigned reg) { return reg == LEO_CELL_REG_HOME || reg == LEO_CELL_REG_ROAMING; }

/* Adds to the message. says = notify state of leo-cell. Returns 0 = nothing added. */
static int cell_bar(unsigned *m, const struct leo_cell_state *s, unsigned says, int wifi, const char *language)
{
	unsigned char *b = (unsigned char *)m;
	const char *t = 0;
	int there = 0, added = 0;
	if (s->version != LEO_CELL_VERSION || !s->have || (says & CELL_SAYS_PLANE)) return 0;     /* the plane is SpringBoard's */
	if (s->age >= 0) {
		if (s->age > CELL_OLD || s->radio == LEO_CELL_RADIO_OFF) t = cell_word(WORD_NO_SERVICE, language);
		else if (s->sim == LEO_CELL_SIM_NONE) t = cell_word(WORD_NO_SIM, language);
		else if (s->sim == LEO_CELL_SIM_NEEDS_PIN || s->sim == LEO_CELL_SIM_NEEDS_PUK) t = cell_word(WORD_LOCKED, language);
		else if (s->sim == LEO_CELL_SIM_REFUSED) t = cell_word(WORD_INVALID, language);
		else if (cell_there(s->voice) || cell_there(s->data)) { there = 1; t = s->carrier; }
		else t = cell_word(s->voice == LEO_CELL_REG_SEARCHING || s->data == LEO_CELL_REG_SEARCHING ? WORD_SEARCHING : WORD_NO_SERVICE, language);
	}
	if (t) {
		unsigned i = 0, max = there ? LEO_CELL_NAME - 1 : 99;
		b[3] = 1;                                                /* bars only with a network */
		if (there) {
			b[0x1c + 3] = 1;
			m[0x18 / 4] |= 4;
			m[(0x1c + 0x5c) / 4] = s->bars > 5 ? 5 : s->bars;
		}
		b[4] = 1;
		b[0x1c + 4] = t[0] != 0;
		if (t[0]) {
			m[0x18 / 4] |= 8 | 0x80;
			for (; i < max && t[i]; ++i) b[0x1c + 0x60 + i] = (unsigned char)t[i];
		}
		added = 1;
	}
	if (!wifi && s->link == LEO_CELL_LINK_UP) {
		b[5] = 1;
		b[0x1c + 5] = 1;
		m[0x18 / 4] |= 0x400;
		m[(0x1c + 0x5fc) / 4] = s->access >= LEO_CELL_ACCESS_3G ? 2 : s->access == LEO_CELL_ACCESS_EDGE ? 1 : 0;
		added = 1;
	}
	return added;
}
