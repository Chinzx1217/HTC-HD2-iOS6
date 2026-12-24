/* sysctl kern.leogps: the switch "GPS (Test)" of the settings page "HTC HD2".
 * Read: anybody, struct leo_gps_state. Write: root only, struct leo_gps_set. No position in it, ever: that goes only to Apple's locationd.
 * The same file is used by the kernel, by leo-wifi-dhcp and by the page. Own code.
 *
 * on = the receiver runs because the page asked for it, at most LEO_GPS_SECONDS, then it goes off by itself. The kernel starts with off
 * and nothing switches it on again at a start. With leo_gps=1 iOS also turns the receiver on when an app wants the position; that is
 * not "on" here, but state shows it. */
#ifndef LEO_GPS_H
#define LEO_GPS_H
enum { LEO_GPS_VERSION = 1, LEO_GPS_SECONDS = 900, LEO_GPS_SEEN_MAX = 0x3fffffff };
enum { LEO_GPS_RECEIVER = 1, LEO_GPS_FOR_IOS = 2 };              /* have: leo_gps=1 or 2; leo_gps=1, /dev/cu.leogps for locationd */
/* the order of GPS_OFF ... GPS_FAILED in IOS6LeoGPS.h */
enum { LEO_GPS_OFF, LEO_GPS_STARTING, LEO_GPS_SEARCHING, LEO_GPS_FIX, LEO_GPS_RESTING, LEO_GPS_FAILED, LEO_GPS_STATES };
/* seen: the page's last change that was carried out (its number * 2 + on), a note of the daemon for the page */
struct leo_gps_set { unsigned int version, on, seen; };
struct leo_gps_state {
	unsigned int version, have, on;
	unsigned int left;                      /* seconds until it goes off by itself */
	unsigned int state;                     /* LEO_GPS_OFF ... */
	int error;                              /* of the last failure */
	unsigned int seconds;                   /* of this search */
	unsigned int listed, heard, used, best; /* satellites the receiver names, those with a signal, those in the position; best signal, dB */
	unsigned int seen, served;              /* served: a daemon that knows this switch runs */
	unsigned int spare[3];
};
#endif
