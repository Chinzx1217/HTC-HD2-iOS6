/* Calls and text messages: the border between the kernel (IOS6LeoCall.h) and the iOS side (leo-phone). An addition to leo_cell_abi.h,
 * which stays as it is. VERSION 1, 25 Dec 2026. Own code.
 *
 * NOT A PHONE TO RELY ON. An emergency call may fail in every part of this. Use another phone for it.
 *
 * sysctl kern.leocall, read and written by ROOT ONLY: there are phone numbers and messages in it. Reading asks the modem nothing and
 * never waits. The program leo-phone reads it and answers the screen over a socket.
 *
 * BOOT ARGUMENT leo_call   0 or missing = nothing exists (have = 0); 1 = watch: shows calls and brings messages, changes no call;
 *                          2 = also hang up, answer, dial and send. Needs leo_cell=1 or 2 as well.
 * THE YES     Dialling and sending work only after `call allow yes` was typed at the serial line, once for one call or one message,
 *             within LEO_CALL_ALLOW_S seconds. No key in here gives that yes. Hanging up is always possible.
 *             Answering needs no typed yes: it is only possible while the phone rings, and only a person's tap sends it.
 * THE RADIO   Nothing here switches it on.
 * NEVER IN A LOG   number, name, text, PDU. Lines on the serial port say "a call", "a message", never whose. */
#ifndef LEO_CALL_ABI_H
#define LEO_CALL_ABI_H

enum { LEO_CALL_VERSION = 1, LEO_CALL_NUMBER = 24 /* + and 20 digits */, LEO_CALL_MAX = 3, LEO_CALL_ALLOW_S = 120, LEO_CALL_ENDED_MS = 4000, LEO_CALL_LEVELS = 7,
	LEO_SMS_PDU = 176 /* service centre and TPDU */, LEO_SMS_PARTS = 6 /* of one message to send */ };

/* have */
enum { LEO_CALL_CAN_WATCH = 1, LEO_CALL_CAN_ACT = 2 };
/* ready */
enum { LEO_CALL_NOT_WATCHING, LEO_CALL_STARTING, LEO_CALL_READY, LEO_CALL_NO_MODEM };
/* state of one call. ENDED stays for LEO_CALL_ENDED_MS, then the place is free */
enum { LEO_CALL_NONE, LEO_CALL_DIALLING, LEO_CALL_RINGS_THERE, LEO_CALL_ACTIVE, LEO_CALL_HELD, LEO_CALL_INCOMING, LEO_CALL_WAITING, LEO_CALL_ENDED };
/* why the last call ended */
enum { LEO_CALL_END_NONE, LEO_CALL_END_NORMAL, LEO_CALL_END_BUSY, LEO_CALL_END_NO_ANSWER, LEO_CALL_END_REFUSED, LEO_CALL_END_MISSED, LEO_CALL_END_NO_MODEM };
enum { LEO_CALL_OUT_EAR, LEO_CALL_OUT_SPEAKER, LEO_CALL_OUT_HEADSET };        /* HEADSET is chosen by the plug, not by an order */
enum { LEO_CALL_VOICE_OFF, LEO_CALL_VOICE_STARTING, LEO_CALL_VOICE_ON, LEO_CALL_VOICE_FAILED };
enum { LEO_SMS_SEND_IDLE, LEO_SMS_SEND_NOW, LEO_SMS_SEND_DONE, LEO_SMS_SEND_FAILED,   /* FAILED: no part went out */
	LEO_SMS_SEND_PARTLY, LEO_SMS_SEND_UNSURE /* the modem did not answer: it may have gone out. Never sent again by itself */ };
/* stat of a stored message, as in 3GPP 27.005 */
enum { LEO_SMS_NEW, LEO_SMS_READ, LEO_SMS_UNSENT, LEO_SMS_SENT };

struct leo_call {
	unsigned char id, state, incoming, hidden;      /* hidden: the caller does not show the number */
	unsigned int seconds;                           /* ACTIVE: talking since */
	char number[LEO_CALL_NUMBER];                   /* "" = not known (yet) */
};
struct leo_sms_raw { unsigned short index, stat; unsigned char bytes, pdu[LEO_SMS_PDU]; };  /* as it lies on the SIM, not looked into */

struct leo_call_state {
	unsigned int version, have, ready;
	unsigned int change;                            /* goes up with every change below */
	struct leo_call call[LEO_CALL_MAX];
	unsigned int ended, allowed_seconds;            /* LEO_CALL_END_..; what is left of the yes, 0 = none */
	unsigned int voice, out, muted, level;
	unsigned int sms_serial;                        /* 0 = no message is waiting; else the one in sms. Take it with LEO_CALL_SMS_TAKEN */
	struct leo_sms_raw sms;
	unsigned int sms_used, sms_total;               /* places on the SIM, 0/0 = not known. Full = nothing more can arrive */
	unsigned int send, send_parts;                  /* LEO_SMS_SEND_..; parts that went out */
	unsigned int spare[8];
};

/* Written by root. Refused (EINVAL) = nothing happens. No call waits for the modem. */
enum {
	LEO_CALL_WATCH = 1,     /* value 1: tell me about calls and messages; 0 = stop. 0 at every start of the phone */
	LEO_CALL_DIAL,          /* number; needs the typed yes and no other call. Digits, + in front. No * and #: those are orders
	                         * to the phone or the network (forwarding, IMEI), not calls */
	LEO_CALL_ANSWER,        /* only while INCOMING */
	LEO_CALL_HANG,          /* everything, also a ringing call. Always, with leo_call=2 */
	LEO_CALL_HANG_WAITING,  /* refuse the WAITING call, the other goes on */
	LEO_CALL_TONE,          /* value: one of 0..9 * #; while ACTIVE */
	LEO_CALL_MUTE, LEO_CALL_OUT, LEO_CALL_LEVEL,    /* value; the sound of the call. OUT: EAR or SPEAKER; LEVEL 0..LEO_CALL_LEVELS - 1 */
	LEO_CALL_SMS_SEND,      /* value = parts, 1..LEO_SMS_PARTS; part[]; needs the typed yes */
	LEO_CALL_SMS_TAKEN,     /* value = sms_serial */
	LEO_CALL_SMS_LOOK,      /* read all messages of the SIM again */
	LEO_CALL_SMS_DELETE,    /* value = index on the SIM. Only after the person has deleted that message */
	LEO_CALL_KEYS_END
};
struct leo_call_set {
	unsigned int version, key, value;
	char number[LEO_CALL_NUMBER];
	struct { unsigned char bytes, pdu[LEO_SMS_PDU]; } part[LEO_SMS_PARTS];
};

#ifdef KERNEL
#ifdef __cplusplus
extern "C" {
#endif
int ios6leo_call_set(const struct leo_call_set *s);
void ios6leo_call_state(struct leo_call_state *s);
/* The sound path, IOS6LeoVoice.h. Returns at once; a thread of its own does the work. */
void ios6leo_voice_want(int on, unsigned out, unsigned muted, unsigned level);
unsigned ios6leo_voice_now(unsigned *out);              /* LEO_CALL_VOICE_.. */
#ifdef __cplusplus
}
#endif
#endif
#endif
