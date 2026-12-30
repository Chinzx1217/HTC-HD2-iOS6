/* sysctl kern.leofreq: the processor's clock. Read: anybody, struct leo_freq_state. Write: root only, struct leo_freq_set.
 * The same file is used by the kernel, by leo-wifi-dhcp and by the settings page. Own code.
 * Steps are written as codes that rise with the clock: 1 = 128 MHz (bus clock), 2 = 245 MHz (the modem's PLL), 10..29 = N * 38.4 MHz.
 * Source of every step: acpu_freq_tbl of the public HD2 kernel tytung/android_kernel_htcleo-2.6.32, acpuclock-scorpion.c.
 * 27..29 (1036, 1075, 1113 MHz) stand there with 1300 mV, the voltage of 998 MHz. No voltage is changed here. */
#ifndef LEO_FREQ_H
#define LEO_FREQ_H
enum { LEO_FREQ_VERSION = 1 };
enum { LEO_F_BUS = 1, LEO_F_MODEM = 2, LEO_F_384 = 10, LEO_F_576 = 15, LEO_F_998 = 26, LEO_F_1113 = 29 };
enum { LEO_FREQ_OFF, LEO_FREQ_USE, LEO_FREQ_TRY };              /* what: as today; these numbers; step max alone for LEO_FREQ_SECONDS */
enum { LEO_FREQ_SECONDS = 20, LEO_FREQ_SETTLED = 60 };          /* no trial and nothing above 998 MHz in the first minute of a start */
struct leo_freq_set { unsigned int version, what, min, max, dark, up, down; };   /* up: load in %, down: ms */
struct leo_freq_state {
	unsigned int version, have;             /* have: boot word leo_freq=1 and a clock setup this code knows */
	unsigned int on, min, max, dark, up, down;
	unsigned int now;                       /* the step in use */
	unsigned int trying, left;              /* step on trial, seconds left */
	unsigned int tried, trials;             /* the last step whose trial ran to its end, and how many did */
	unsigned int failed;                    /* a switch did not finish: the clock is left alone since then */
	unsigned int hops, load;
	unsigned int spare[4];
};
static inline int leo_freq_good(unsigned int s) { return s == LEO_F_BUS || s == LEO_F_MODEM || (s >= LEO_F_384 && s <= LEO_F_1113); }
static inline unsigned int leo_freq_khz(unsigned int s) { return s == LEO_F_BUS ? 128000u : s == LEO_F_MODEM ? 245000u : s * 38400u; }
/* may stop the phone: only after a trial */
static inline int leo_freq_risky(unsigned int s) { return s > LEO_F_998 || s == LEO_F_MODEM; }
static inline int leo_freq_fits(const struct leo_freq_set *s)
{
	return leo_freq_good(s->min) && leo_freq_good(s->max) && leo_freq_good(s->dark) && s->max >= LEO_F_384 && s->min <= s->max &&
	       s->dark <= s->max && s->up >= 40 && s->up <= 95 && s->down >= 20 && s->down <= 3000;
}
#endif
