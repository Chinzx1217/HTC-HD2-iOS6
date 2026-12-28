/* Joining a saved network by itself when the present one is gone. The rules only: no system call in here, tested on the PC.
 * The driver (IOS6LeoWiFiController) keeps ONE network and tries that one again by itself; everything about the others is here. Own code. */
#ifndef LEO_WIFI_AUTO_H
#define LEO_WIFI_AUTO_H
enum { LEO_AUTO_CONNECTED = 4, LEO_AUTO_SAVED = 32, LEO_AUTO_SEEN = 48, LEO_AUTO_BAD = 4 };
/* seconds */
enum { LEO_AUTO_GRACE = 10,     /* the driver has this long to come back to the present network */
       LEO_AUTO_START = 20,     /* the same after the start of the phone */
       LEO_AUTO_HAND = 45,      /* somebody is joining a network on the Wi-Fi page: hands off */
       LEO_AUTO_LEFT = 120,     /* a network that was left by hand is not taken again for so long */
       LEO_AUTO_SCAN = 20, LEO_AUTO_TRY = 25, LEO_AUTO_REST = 600 /* one that did not let us in */ };
struct leo_auto_name { unsigned char len, ssid[32]; };
struct leo_auto_net { struct leo_auto_name name; int secure, rssi; };  /* secure: 0 open, 1 WPA2, 2 = cannot be joined */
struct leo_auto_in {
	unsigned long long now;
	int state, scanning, lit, off;  /* off: the Wi-Fi switch, or airplane mode */
	unsigned generation;            /* of the driver's list of networks */
	struct leo_auto_name name;      /* the network the driver has or wants; len 0 = none */
	struct leo_auto_name own;       /* the one network it keeps and looks for by itself */
};
struct leo_auto_ops {               /* 0 = done */
	int (*scan)(void);
	int (*join)(const struct leo_auto_name *);
	int (*back)(const struct leo_auto_name *);      /* the driver shall look for its former network again */
	int (*saved)(struct leo_auto_net *, int most);  /* number of them */
	int (*seen)(struct leo_auto_net *, int most);
};
struct leo_auto {
	struct leo_auto_name here, wanted, trying, left, bad[LEO_AUTO_BAD];
	unsigned long long next, until, left_until, bad_until[LEO_AUTO_BAD];
	unsigned generation, round;
	int away, phase, tried;
};
int leo_auto_same(const struct leo_auto_name *, const struct leo_auto_name *);
void leo_auto_step(struct leo_auto *, const struct leo_auto_in *, const struct leo_auto_ops *);     /* once a second */
#endif
