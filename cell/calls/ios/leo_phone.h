/* Between the root program leo-phone and the phone screen: one question, one answer, over a local socket that only root and mobile may use.
 * And the part of leo-phone that decides (phone.c), which also runs on the PC. Own code. Nothing in here is ever logged. */
#ifndef LEO_PHONE_H
#define LEO_PHONE_H
#include "leo_sms.h"
#define LEO_PHONE_SOCKET "/private/var/run/leo-phone.sock"
enum { LEO_PHONE_VERSION = 1, LEO_PHONE_KEEP = 100, LEO_PHONE_TEXT = 2000, LEO_PHONE_LINKS = LEO_SMS_MOST, LEO_PHONE_RECENTS_KEEP = 100 };

enum { LEO_PHONE_LOOK, LEO_PHONE_LIST, LEO_PHONE_DIAL, LEO_PHONE_ANSWER, LEO_PHONE_HANG, LEO_PHONE_HANG_WAITING, LEO_PHONE_TONE, LEO_PHONE_MUTE, LEO_PHONE_OUT, LEO_PHONE_LEVEL,
	LEO_PHONE_SEND,         /* number, text */
	LEO_PHONE_DELETE,       /* value = id; also from the SIM */
	LEO_PHONE_SEEN,         /* value = id */
	LEO_PHONE_RECENTS,
	LEO_PHONE_FORGET,       /* value = id of a recent call, 0 = all */
	LEO_PHONE_ASKS };
struct leo_phone_ask { unsigned version, what, value, front /* the screen is in front */; char number[LEO_CALL_NUMBER]; char text[LEO_PHONE_TEXT]; };
/* result: 0 done, below 0 LEO_SMS_E_.., or LEO_PHONE_REFUSED = the kernel did not take it (no yes typed, no modem, another call) */
enum { LEO_PHONE_REFUSED = -10 };
struct leo_phone_say { unsigned version; int result; unsigned count, change; /* messages; behind this answer only for LEO_PHONE_LIST */ unsigned recents, recents_change; /* the same for LEO_PHONE_RECENTS */ struct leo_call_state call; /* without sms */ };
struct leo_phone_message {
	unsigned id;
	unsigned char from_us, is_new, cut /* a part is missing */, sent /* from_us: LEO_SMS_SEND_.. */;
	unsigned char links; unsigned short link[LEO_PHONE_LINKS];      /* places on the SIM */
	unsigned short year; unsigned char month, day, hour, minute;    /* as the network wrote it; year 0 = not known */
	char who[LEO_SMS_FROM], text[LEO_PHONE_TEXT];
};

/* a call of before. The only thing that leo-phone writes to a file: /private/var/mobile/Library/CallHistory/leo-recents, root only (0600) */
enum { LEO_PHONE_OUTGOING, LEO_PHONE_INCOMING, LEO_PHONE_MISSED, LEO_PHONE_DECLINED };
struct leo_phone_recent { unsigned id; unsigned char kind, hidden, spare[2]; unsigned seconds /* talked */, spare2; long long time /* 1970, when it began */; char who[LEO_CALL_NUMBER]; };
struct leo_phone_recents { unsigned magic /* "LRC1" */, count, next_id, spare; struct leo_phone_recent list[LEO_PHONE_RECENTS_KEEP]; };      /* oldest first */
enum { LEO_PHONE_RECENTS_MAGIC = 0x3143524c };

/* what leo-phone does with the world; the PC test has its own */
struct leo_phone_ops {
	int (*set)(const struct leo_call_set *s);       /* 0 = taken by the kernel */
	void (*ring)(const char *number, int hidden);   /* "Answer / Decline" with the ringing tone */
	void (*talk)(const char *number);               /* "Call in progress / End", because no phone screen is there */
	void (*no_alert)(void);                         /* takes back ring or talk */
	void (*tell)(const struct leo_phone_message *m);
	long long (*clock)(void);                       /* seconds since 1970 */
	void (*keep)(const struct leo_phone_recents *r);
};
struct leo_phone {
	struct leo_phone_message list[LEO_PHONE_KEEP]; unsigned count, next_id, change, ref;
	struct leo_sms_join join;
	unsigned long long known[256];                  /* what was read at each place of the SIM */
	int watching, alert /* 1 ring 2 talk */;
	unsigned heard, rings, talks, quiet, sending;   /* seconds: the screen last asked, it rings since, talking since, no alert until; id of the message on its way */
	struct leo_phone_recents recents; unsigned recents_change;
	struct { unsigned char on, talked; struct leo_phone_recent r; } track[LEO_CALL_MAX];
};
/* What was read from the file: taken only if it makes sense. 0 = taken */
int leo_phone_recents_load(struct leo_phone *p, const void *bytes, unsigned n);
/* One look at the state; now = seconds since the start, never 0. Returns 1 if there may be another message at once. */
int leo_phone_step(struct leo_phone *p, const struct leo_call_state *s, unsigned now, const struct leo_phone_ops *ops);
int leo_phone_order(struct leo_phone *p, const struct leo_phone_ask *a, unsigned now, const struct leo_phone_ops *ops);
/* a button of the alert: 1 = answer or (talk) back to the call, 0 = decline or end, -1 = it went away */
void leo_phone_button(struct leo_phone *p, int yes, unsigned now, const struct leo_phone_ops *ops);
#endif
