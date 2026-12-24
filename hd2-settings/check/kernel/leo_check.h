/* sysctl kern.leocheck: what the page "Hardware Check" and the start protection of the settings page need to know.
 * Read: anybody, struct leo_check_state. Only looks: no bus, no modem, no waiting. No position, no names, no addresses in it.
 * Write: root only, struct leo_check_set, one key of the fixed list. Every action ends by itself.
 * A number that is not known is said to be unknown (0 or -1 as written here), it is never made up. Own code.
 * The same file is used by the kernel, by leo-wifi-dhcp and by the page. */
#ifndef LEO_CHECK_H
#define LEO_CHECK_H
#include "leo_light_look.h"             /* struct leo_check_sensor, from the light patch */
enum { LEO_CHECK_VERSION = 1 };
enum {
	LEO_C_SENSORS = 1,      /* bit 0 light, bit 1 proximity: read them for LEO_C_SENSOR_SECONDS, also when iOS does not ask; 0 = end */
	LEO_C_JACK,             /* 1: make the headphone contact readable, if no sound has done that yet; refused while something plays */
	LEO_C_EAR,              /* 1: a tone of one second from the earpiece, at its lowest level; see ear and ear_result */
	LEO_C_LED,              /* 1 green, 2 amber, 3 blink for LEO_C_LED_SECONDS; 0 = back to normal. The light follows within a second */
	LEO_C_RADIO,            /* 1: ask the modem once if its radio is on and how strong the signal is. It changes nothing; 27 seconds at most */
	LEO_C_TOUCH,            /* "Faster Touch": 1 = look at the touch line every 2 ms, 0 = as before. Until the next start of the phone */
	LEO_C_NOTE,             /* a word of leo-wifi-dhcp for the page, see leo_clean.h; 0 = this start is not decided yet */
	LEO_C_KEYS_END
};
enum { LEO_C_SENSOR_SECONDS = 30, LEO_C_LED_SECONDS = 10, LEO_C_EAR_HZ = 1000, LEO_C_EAR_MS = 1000, LEO_C_TOUCH_MS = 2 };
/* have: one bit 1 << n for each part that exists in this start of the phone */
enum { LEO_CH_AUDIO = 1, LEO_CH_MIC, LEO_CH_LED, LEO_CH_RADIO, LEO_CH_CARD, LEO_CH_BT, LEO_CH_KEYS, LEO_CH_TOUCH };
enum { LEO_JACK_UNKNOWN, LEO_JACK_OUT, LEO_JACK_IN };
enum { LEO_RUN_NEVER, LEO_RUN_NOW, LEO_RUN_DONE, LEO_RUN_FAILED };      /* ear, radio_ask */
enum { LEO_RADIO_UNKNOWN, LEO_RADIO_ON, LEO_RADIO_OFF };
enum { LEO_BT_PATCH_NOT_YET, LEO_BT_PATCH_LOADED, LEO_BT_PATCH_FAILED };
enum { LEO_KEY_HOME, LEO_KEY_POWER, LEO_KEY_UP, LEO_KEY_DOWN, LEO_KEY_UNUSED, LEO_KEY_GREEN, LEO_KEY_BACK, LEO_KEY_WINDOWS, LEO_KEY_COUNT };
struct leo_check_set { unsigned int version, key, value; };
struct leo_check_state {
	unsigned int version, have;
	struct leo_check_sensor sensor[2];      /* light, proximity */
	unsigned int jack;                      /* LEO_JACK_... */
	unsigned int ear;                       /* LEO_RUN_..., of the last tone */
	int ear_result;                         /* 0, or the error of the sound driver; -1 while it is not DONE or FAILED */
	unsigned int led;                       /* what the light was last told: 0 unknown, 1 off, 2 green, 3 amber, 4 blink */
	unsigned int led_errors;
	unsigned int radio_ask;                 /* LEO_RUN_..., of the last question */
	unsigned int radio;                     /* LEO_RADIO_..., the answer */
	int signal;                             /* dBm, 0 = none measured */
	int radio_age;                          /* seconds since that answer, -1 = none yet */
	unsigned int card_reads, card_failed;   /* requests for the memory card since the start, and those that failed */
	unsigned int card_restarts, card_stopped;       /* transfers begun again; 1 = the driver has given the card up */
	unsigned int bt_power, bt_patch;        /* the chip is on; LEO_BT_PATCH_... */
	unsigned int bt_rx, bt_tx;              /* bytes since the start of the phone */
	unsigned int keys[LEO_KEY_COUNT];       /* how often each key went down since the start of the phone */
	unsigned int touch;                     /* 1 = "Faster Touch" is on */
	unsigned int board_starts;              /* SpringBoard was started so often */
	unsigned int board_crashes;             /* and ended so often otherwise than by itself or by signal 15 */
	unsigned int note;                      /* LEO_C_NOTE */
	unsigned int spare[7];
};
#endif
