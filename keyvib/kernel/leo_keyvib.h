/* sysctl kern.leokeyvib: a short vibration for each key of the on-screen keyboard.
 * Read: anybody, struct leo_keyvib_state. Write: struct leo_keyvib_set; LEO_KEYVIB_LEVEL root only, LEO_KEYVIB_TAP anybody.
 * The same file is used by the kernel, by leo-back.dylib and leo-search.dylib, by leo-wifi-dhcp and by the page. Own code. */
#ifndef LEO_KEYVIB_H
#define LEO_KEYVIB_H
enum { LEO_KEYVIB_VERSION = 1 };
enum {
	LEO_KEYVIB_LEVEL = 1,   /* 0 off (default), 1 light, 2 medium, 3 strong. Only the length of the pulse: the motor knows on and off */
	LEO_KEYVIB_TAP          /* value 0: a key was pressed. Does nothing while the level is 0, the screen is dark or anything else vibrates */
};
enum { LEO_KEYVIB_LEVELS = 4 };
struct leo_keyvib_set { unsigned int version, key, value; };
struct leo_keyvib_state {
	unsigned int version;
	unsigned int have;              /* 1 = this start of the phone has the motor (leo_vib=1); 0 = hide the row */
	unsigned int level;             /* the wish, kept also while ready is 0 */
	unsigned int ready;             /* 0 = the switch "Vibration" is off, so keys do not vibrate either */
	unsigned int ms[LEO_KEYVIB_LEVELS];     /* length of the pulse for each level, [0] = 0 */
	unsigned int taps, pulses, skipped;     /* since the start of the phone; taps count only while the level is not 0 */
	unsigned int spare[5];
};
#endif
