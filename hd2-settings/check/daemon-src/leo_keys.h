/* sysctl kern.leokeys: the light of the five keys below the screen.
 * Read: anybody, struct leo_keys_state. Write: root only, struct leo_keys_set, one key; a value outside its range is refused.
 * The same file is used by the kernel, by leo-wifi-dhcp and by the page. Own code. */
#ifndef LEO_KEYS_H
#define LEO_KEYS_H
enum { LEO_KEYS_VERSION = 1 };
enum {
	LEO_KEYS_LIGHT = 1,     /* 0, 1. 0 = always dark, no missed notification either */
	LEO_KEYS_TIMEOUT,       /* 5..60 seconds after the screen came on or a key was pressed; LEO_KEYS_SCREEN = as long as the screen is on */
	LEO_KEYS_ANIM,          /* LEO_ANIM_... */
	LEO_KEYS_FADE_IN,       /* 0..2000 ms, 0 = at once. Only LEO_ANIM_FADE uses it */
	LEO_KEYS_FADE_OUT,      /* 0..2000 ms, the same. When the screen goes off the keys go off at once */
	LEO_KEYS_BREATH,        /* 1000..8000 ms for one breath: LEO_ANIM_BREATH and the missed notification */
	LEO_KEYS_MISSED,        /* 0, 1: breathe for a missed notification while the screen is off, at most LEO_KEYS_BREATHS times */
	LEO_KEYS_PREVIEW,       /* 1 = play the present animation once; refused while the screen or the light is off */
	LEO_KEYS_DEFAULTS,      /* 1 = 1..7 back */
	LEO_KEYS_END
};
enum { LEO_KEYS_SCREEN = 255, LEO_KEYS_BREATHS = 20 };
enum { LEO_ANIM_NONE, LEO_ANIM_FADE, LEO_ANIM_BREATH, LEO_ANIM_BLINK, LEO_ANIM_FLASH, LEO_ANIM_END };
/* Defaults. HTC: plain on and off. The 10 seconds are those of the Linux driver for this phone
 * (board-htcleo-btn_backlight-manager.c); HTC's own number was not found. The three times below
 * do nothing until an animation is chosen. */
enum { LEO_KEYS_D_TIMEOUT = 10, LEO_KEYS_D_FADE_IN = 300, LEO_KEYS_D_FADE_OUT = 600, LEO_KEYS_D_BREATH = 3000 };
enum { LEO_KEYS_LED_OFF = 1 << 16 };    /* in have: nothing counts as missed now, the notification light is switched off */
struct leo_keys_set { unsigned int version, key, value; };
struct leo_keys_state {
	unsigned int version;
	unsigned int have;              /* bit n = key n works at this start; 0 with leo_keylight=0. Bit 7 needs leo_led=2 */
	unsigned int light, timeout, anim, fade_in, fade_out, breath, missed;   /* the values of 1..7, in this order */
	unsigned int previewing;
	unsigned int defaults[8];       /* [n] = default of key n, [0] = 0 */
	unsigned int spare[4];
};
#endif
