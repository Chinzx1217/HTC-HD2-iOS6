/* sysctl kern.leotest: the test features of the settings page "HTC HD2".
 * Read: anybody, struct leo_test_state. Write: root only, struct leo_test_set, one key of the fixed list, limits checked.
 * An own node beside kern.leohd2, so that any mix of older and newer kernel, daemon and page works. Own code.
 * The same file is used by the kernel, by leo-wifi-dhcp and by the page. */
#ifndef LEO_TEST_H
#define LEO_TEST_H
enum { LEO_TEST_VERSION = 1 };
/* features; one bit 1 << key, four bits of level at key * 4 */
enum { LEO_T_STANDBY = 1, LEO_T_FAST, LEO_T_WIFI, LEO_T_USB, LEO_T_BIAS, LEO_T_PICTURE /* its switch is in kern.leohd2, LEO_HD2_PICTURE */, LEO_T_END };
/* not test features: a calibration runs (1, ends by itself) or ends (0); Wi-Fi stays on while the phone is locked, an ordinary
 * switch (its bit in have and its place in level are used like the others'); then notes of the daemon for the page;
 * the axis map of the compass (0 = the one of the start), an ordinary setting too */
enum { LEO_T_WIFI_ALWAYS = 7, LEO_T_SEEN = 8, LEO_T_STOPPED, LEO_T_TRYING, LEO_T_BEGUN, LEO_T_MAP, LEO_T_MEASURE, LEO_T_KEYS };
enum { LEO_T_ALL = 0x7e, LEO_T_LEVELS = 0x0ffffff0, LEO_T_SECONDS = 120, LEO_T_BIAS_MAX = 2200, LEO_T_DAC_MAX = 127, LEO_T_SEEN_MAX = 0x07ffffff };
enum { LEO_T_NOT_AT_START = 1 << LEO_T_USB };   /* never switched on by a start of the phone */
enum { LEO_USB_OFF, LEO_USB_ON, LEO_USB_NO_PC, LEO_USB_NO_MEMORY };
struct leo_test_set { unsigned int version, key, value; short bias[3], dac[3]; };       /* the numbers count for LEO_T_BIAS only */
struct leo_test_state {
	unsigned int version, have, level;      /* have: this kernel can do it; level: as it is now */
	unsigned int seen, stopped, trying, begun;
	unsigned int dark;                      /* the screen is off */
	unsigned int usb;                       /* LEO_USB_..., what became of the switch */
	unsigned int map;                       /* axis map of the compass in use, like 243 */
	unsigned int left;                      /* seconds the calibration still runs */
	unsigned int sample;                    /* counts compass measurements; 0 = none yet */
	int raw[3], dac[3], direction, raw_ms;  /* compass, chip axes: one measurement and the range it was MADE with, its age */
	int acc[3], acc_ms;                     /* accelerometer, iOS axes, 256 = 1 g, its age; -1 = none */
	unsigned int can;                       /* keys the kernel takes now; have can lack one of them until its driver runs */
	unsigned int spare[3];
};
static inline unsigned int leo_test_max(unsigned int key) { return key == LEO_T_STANDBY ? 3u : key < LEO_T_END && key ? 1u : 0u; }
static inline unsigned int leo_test_level(unsigned int levels, unsigned int key) { return levels >> key * 4 & 15u; }
static inline unsigned int leo_test_with(unsigned int levels, unsigned int key, unsigned int level) { return (levels & ~(15u << key * 4)) | level << key * 4; }
static inline int leo_test_bias_good(const short *bias, const short *dac)
{
	int i;
	for (i = 0; i < 3; ++i)
		if (bias[i] > LEO_T_BIAS_MAX || bias[i] < -LEO_T_BIAS_MAX || dac[i] > LEO_T_DAC_MAX || dac[i] < -LEO_T_DAC_MAX) return 0;
	return 1;
}
/* the six numbers in one for the page's file */
static inline long long leo_test_pack(const short *bias, const short *dac)
{
	long long v = 0;
	int i;
	for (i = 0; i < 3; ++i) v = v << 13 | (bias[i] + 4096);
	for (i = 0; i < 3; ++i) v = v << 8 | (dac[i] + 128);
	return v;
}
static inline int leo_test_unpack(long long v, short *bias, short *dac)
{
	int i;
	if (v < 0) return 0;
	for (i = 2; i >= 0; --i, v >>= 8) dac[i] = (short)((int)(v & 255) - 128);
	for (i = 2; i >= 0; --i, v >>= 13) bias[i] = (short)((int)(v & 8191) - 4096);
	return leo_test_bias_good(bias, dac);
}
/* sector 0 of HD2SAVE.BIN behind the GPU's record. An older daemon writes zeros there: then everything is off */
enum { LEO_TEST_MAGIC = 0x31545354, LEO_TEST_AT = 24 };
struct leo_test_record {
	unsigned int magic, level, trying, stopped;
	unsigned int order;                     /* keys, four bits each, the one changed last in the lowest */
	unsigned int seen;                      /* last change of the page that was carried out */
	short bias[3], dac[3];
	unsigned int check;
};
static inline unsigned int leo_test_sum(const struct leo_test_record *r)
{
	const unsigned char *p = (const unsigned char *)r;
	unsigned int h = 0x811c9dc5u, i;
	for (i = 0; i < sizeof *r - sizeof r->check; ++i) h = (h ^ p[i]) * 0x01000193u;
	return h;
}
static inline int leo_test_good(const struct leo_test_record *r)
{
	unsigned int key;
	if (r->magic != LEO_TEST_MAGIC || r->check != leo_test_sum(r) || (r->level & ~(unsigned int)LEO_T_LEVELS) || ((r->trying | r->stopped) & ~(unsigned int)LEO_T_ALL)) return 0;
	for (key = 1; key < LEO_T_END; ++key) if (leo_test_level(r->level, key) > leo_test_max(key)) return 0;
	return leo_test_bias_good(r->bias, r->dac);
}
#endif
