/* The mobile network in the status bar: bars, name of the network or "No SIM", and the E / 3G sign. Included by statusbar.c only.
 * There is one override for the whole bar, so this goes into the same message as the Wi-Fi icon. Apple's CommCenter is not used. Own code.
 *
 * SpringBoard itself writes "Searching…" for ever, because nobody answers it. So this says what is true instead (28 Dec):
 *   airplane mode                     nothing: SpringBoard shows the plane
 *   nobody has asked the modem        No Service (no mobile part in the kernel, the SIM start is off or has not begun, no answer)
 *   the radio is off                  No Service
 *   no card (see cell_absent)         No SIM
 *   card locked, not usable           Locked SIM, Invalid SIM
 *   registered                        the name the network gives
 *   it searches                       Searching…, at most CELL_SEARCH seconds in a row, then No Service
 *   refused, or not searching         No Service
 *
 * Places read from UIKit-2380.17: items 3 signal, 4 service, 5 data sign. u32 at 0x18: 4 signal bars, 8 service text, 0x80 kind of the
 * service (0 = text), 0x400 data sign. Values from 0x1c: +0x5c bars, +0x60 text (100 bytes, UTF-8), +0x5f0 kind, +0x5fc sign:
 * 0 = GPRS, 1 = EDGE, 2 = 3G. */
#include "leo_cell_abi.h"
enum { CELL_SAYS_PLANE = 16, CELL_OLD = 300 /* seconds without an answer of the modem; looking for networks takes up to 180 */, CELL_DARK = 720 /* with the screen dark the kernel asks every 600 */, CELL_SEARCH = 180, CELL_WORDS = 5 };
enum { WORD_NO_SERVICE, WORD_SEARCHING, WORD_NO_SIM, WORD_LOCKED, WORD_INVALID };

/* Apple's own words, SpringBoard.strings: NO_SERVICE SEARCHING NO_SIM LOCKED_SIM BAD_SIM */
static const char *cell_word(int which, const char *language)
{
	static const char *const words[4][CELL_WORDS] = {
		{ "No Service", "Searching…", "No SIM", "Locked SIM", "Invalid SIM" },
		{ "无服务", "正在搜索…", "无 SIM 卡", "SIM 卡已锁定", "无效 SIM 卡" },
		{ "沒有服務", "正在搜尋⋯", "無 SIM 卡", "SIM 已鎖定", "無效的 SIM" },
		{ "圏外", "検索中…", "SIMなし", "ロックされたSIM", "不正なSIMです" },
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
static int cell_known(const struct leo_cell_state *s) { return s->version == LEO_CELL_VERSION && s->have && s->age >= 0 && s->age <= (s->asked == LEO_CELL_ASK_FAILED ? CELL_OLD : CELL_DARK) && s->radio != LEO_CELL_RADIO_OFF; }
/* The kernel itself has judged "no card" with the radio on, then switched it off and asks no more (cell\\data\\apply.py) */
static int cell_settled(const struct leo_cell_state *s) { return s->version == LEO_CELL_VERSION && s->have && s->sim == LEO_CELL_SIM_NONE && s->radio == LEO_CELL_RADIO_OFF && s->verdict == LEO_CELL_V_NO_SIM; }
static int cell_searches(const struct leo_cell_state *s)
{
	return cell_known(s) && s->sim == LEO_CELL_SIM_READY && !cell_there(s->voice) && !cell_there(s->data) && s->voice != LEO_CELL_REG_DENIED
		&& (s->voice == LEO_CELL_REG_SEARCHING || s->data == LEO_CELL_REG_SEARCHING);
}

/* Once a second. The modem says "no card" also while the radio is off (the card has no power then) and may say it before it has read the card.
 * So it counts only with the radio on, in three separate answers in a row over a minute; until then No Service. An answer is new when its age falls. */
static int cell_absent(const struct leo_cell_state *s)
{
	static unsigned answers, seconds;
	static int age;
	if (cell_settled(s)) { answers = seconds = 0; return 1; }
	if (!cell_known(s) || s->radio != LEO_CELL_RADIO_ON || s->sim != LEO_CELL_SIM_NONE) return answers = seconds = 0;
	if (!answers || s->age < age) ++answers;
	age = s->age;
	return ++seconds >= 60 && answers >= 3;
}

/* Adds to the message. plane = airplane mode; searched = seconds in a row that cell_searches(). Returns 0 = nothing added. */
static int cell_bar(unsigned *m, const struct leo_cell_state *s, int plane, unsigned searched, int wifi, const char *language)
{
	unsigned char *b = (unsigned char *)m;
	const char *t;
	int there = 0;
	unsigned i = 0;
	if (plane) return 0;
	if (cell_settled(s)) t = cell_word(WORD_NO_SIM, language);
	else if (!cell_known(s)) t = cell_word(WORD_NO_SERVICE, language);
	else if (s->sim == LEO_CELL_SIM_NONE) t = cell_word(WORD_NO_SIM, language);
	else if (s->sim == LEO_CELL_SIM_NEEDS_PIN || s->sim == LEO_CELL_SIM_NEEDS_PUK) t = cell_word(WORD_LOCKED, language);
	else if (s->sim == LEO_CELL_SIM_REFUSED) t = cell_word(WORD_INVALID, language);
	else if (cell_there(s->voice) || cell_there(s->data)) { there = 1; t = s->carrier; }
	else t = cell_word(cell_searches(s) && searched <= CELL_SEARCH ? WORD_SEARCHING : WORD_NO_SERVICE, language);
	b[3] = 1;                                                        /* bars only with a network */
	if (there) {
		b[0x1c + 3] = 1;
		m[0x18 / 4] |= 4;
		m[(0x1c + 0x5c) / 4] = s->bars > 5 ? 5 : s->bars;
	}
	b[4] = 1;
	b[0x1c + 4] = t[0] != 0;
	if (t[0]) {
		unsigned max = there ? LEO_CELL_NAME - 1 : 99;
		m[0x18 / 4] |= 8 | 0x80;
		for (; i < max && t[i]; ++i) b[0x1c + 0x60 + i] = (unsigned char)t[i];
	}
	if (!wifi && s->have && s->link == LEO_CELL_LINK_UP) {
		b[5] = 1;
		b[0x1c + 5] = 1;
		m[0x18 / 4] |= 0x400;
		m[(0x1c + 0x5fc) / 4] = s->access >= LEO_CELL_ACCESS_3G ? 2 : s->access == LEO_CELL_ACCESS_EDGE ? 1 : 0;
	}
	return 1;
}
/* Leaves the text to SpringBoard, where the library of home1228 writes the name of the Wi-Fi network (its switch "Full Status Bar").
 * Only while no network is registered (then the bars bit 4 is not there); the bars and the sign stay as they are. */
static void cell_leave(unsigned *m)
{
	unsigned char *b = (unsigned char *)m;
	if (m[0x18 / 4] & 4) return;
	b[4] = b[0x1c + 4] = 0;
	m[0x18 / 4] &= ~(8u | 0x80u);
	for (unsigned i = 0; i < 100; ++i) b[0x1c + 0x60 + i] = 0;
}
