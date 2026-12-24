/* The risky switches (GPU, Fast Drawing, Faster Touch, everything under "test features") and how they live through a restart.
 *
 * Sector 0 of HD2SAVE.BIN from byte LEO_CLEAN_AT. "end" is OPEN from the start of the phone until its orderly end; only then it is
 * CLEAN. Values count at the next start only with CLEAN. An older daemon writes zeros here: then there is no record.
 * The same file is used by leo-wifi-dhcp and by the page. Own code. */
#ifndef LEO_CLEAN_H
#define LEO_CLEAN_H
#include "leo_test.h"
/* the risky keys: 1..6 are those of leo_test.h */
enum { LEO_R_GPU = 8, LEO_R_SPEED, LEO_R_TOUCH, LEO_R_END };
enum { LEO_R_ALL = LEO_T_ALL | 1 << LEO_R_GPU | 1 << LEO_R_SPEED | 1 << LEO_R_TOUCH };
enum { LEO_CLEAN_MAGIC = 0x314e4c43, LEO_CLEAN_AT = 64 };
enum { LEO_END_OPEN, LEO_END_CLEAN, LEO_END_BOARD /* orderly, but SpringBoard had crashed with a risky switch not at its default */, LEO_END_COUNT };
struct leo_clean_record {
	unsigned int magic, end;
	unsigned int run;                       /* starts in a row without an orderly end, this one included; at least 1 */
	unsigned int held;                      /* 1 = the GPU was turned off after crashes and waits for the user */
	unsigned int harmless;                  /* bits of leo_hd2.h: vibration, back key, light. They count without CLEAN too */
	unsigned int chosen;                    /* risky keys the user has set; the others are at their default. A bad end forgets those that were set to on */
	unsigned int seen;                      /* last change of the page that was carried out */
	unsigned int told;                      /* number of the last notice */
	unsigned int ram;                       /* kept for "More Memory" */
	unsigned char level[12];                /* by risky key, counts if chosen */
	short bias[3], dac[3];                  /* compass correction; the numbers stay, its switch is a risky one */
	unsigned int check;
};
static inline unsigned int leo_clean_sum(const struct leo_clean_record *r)
{
	const unsigned char *p = (const unsigned char *)r;
	unsigned int h = 0x811c9dc5u, i;
	for (i = 0; i < sizeof *r - sizeof r->check; ++i) h = (h ^ p[i]) * 0x01000193u;
	return h;
}
static inline unsigned int leo_risky_max(unsigned int key) { return !(LEO_R_ALL >> key & 1) ? 0u : key < LEO_T_END ? leo_test_max(key) : 1u; }
static inline int leo_clean_good(const struct leo_clean_record *r)
{
	unsigned int key;
	if (r->magic != LEO_CLEAN_MAGIC || r->check != leo_clean_sum(r) || r->end >= LEO_END_COUNT || !r->run || r->held > 1
	    || (r->chosen & ~(unsigned int)LEO_R_ALL)) return 0;
	for (key = 0; key < sizeof r->level; ++key) if (r->level[key] > (key < LEO_R_END ? leo_risky_max(key) : 0u)) return 0;
	return leo_test_bias_good(r->bias, r->dac);
}
/* The word for the page (kern.leocheck, note). why; which risky keys were on before and are off now; the number of the notice:
 * the page keeps the last one it has shown and so says it once. */
enum { LEO_WHY_NOTHING = 1, LEO_WHY_CRASH, LEO_WHY_CRASHES, LEO_WHY_BOARD, LEO_WHY_NO_RECORD };
static inline unsigned int leo_note_make(unsigned int why, unsigned int lost, unsigned int number) { return why | (lost >> 1 & 0xfffu) << 4 | number << 16; }
static inline unsigned int leo_note_why(unsigned int note) { return note & 15u; }
static inline unsigned int leo_note_lost(unsigned int note) { return (note >> 4 & 0xfffu) << 1; }
static inline unsigned int leo_note_number(unsigned int note) { return note >> 16; }
/* What the page may ask for "Hardware Check": state of the notification LEO_ASK_NAME = number * 16 + one of these. Not in a file, so
 * nothing old is ever carried out. Each one ends by itself in the kernel. */
#define LEO_ASK_NAME "org.htcleo.check"
enum { LEO_ASK_LOOK = 1 /* sensors and headphone contact */, LEO_ASK_END, LEO_ASK_EAR, LEO_ASK_RADIO, LEO_ASK_LED /* + 0..3 */, LEO_ASK_LAST = LEO_ASK_LED + 3 };
#endif
