/* The Windows key (middle key below the screen) as a key with a choice, like the Action button of new iPhones.
 * The kernel only tells that it was pressed, held and released, as interest messages of the service "LeoButtons".
 * What happens then is decided by winkey.c inside SpringBoard, from the choice of the page Settings > HTC HD2.
 *
 * sysctl kern.leowinkey. Read: anybody, struct leo_winkey_state. Write: struct leo_winkey_set, only the SpringBoard that
 * was started with leo-search.dylib. The same file is used by the kernel, by winkey.c and by the page. Own code. */
#ifndef LEO_WINKEY_H
#define LEO_WINKEY_H
enum { LEO_WINKEY_VERSION = 1 };
enum {
	LEO_WINKEY_LISTEN = 1,  /* value 1: SpringBoard hears the key from now on; the page shows its row only then */
	LEO_WINKEY_RINGER       /* value 0: turn the ringer the other way, exactly as the green key does */
};
/* iokit_vendor_specific_msg(0x1ec) and so on; 0x1eb is the back key */
#define LEO_WINKEY_DOWN 0xE3FF81ECU
#define LEO_WINKEY_HELD 0xE3FF81EDU     /* once, after LEO_WINKEY_HOLD_MS, while it is still down */
#define LEO_WINKEY_UP   0xE3FF81EEU     /* always, also after HELD */
#define LEO_WINKEY_HOLD_MS 500U
struct leo_winkey_set { unsigned int version, key, value; };
struct leo_winkey_state {
	unsigned int version;
	unsigned int ready;             /* 1 = SpringBoard listens */
	unsigned int presses, holds;    /* since the start of the phone */
	unsigned int spare[4];
};
#endif
