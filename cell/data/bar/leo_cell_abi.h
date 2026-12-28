/* The border between the modem side (IOS6LeoCell.h, kernel) and the iOS side (status bar, settings, network interface).
 * Owner of this file: the modem side. VERSION 1, 25 Dec 2026. Fields are only added in "spare"; anything else = new version.
 * The same file is used by the kernel, by the network interface and by the programs and the settings page. Own code.
 *
 * WHO DOES WHAT
 *   modem side  talks to the modem (AT commands, dialling, PPP), knows SIM, signal, operator and the state of the connection,
 *               makes sysctl kern.leocell, and hands over and takes PLAIN IPv4 PACKETS. No PPP and no Ethernet header is ever seen outside.
 *   iOS side    makes the interface (say pdp_ip0, point to point, no ARP, no broadcast), gives it address, route and DNS from
 *               struct leo_cell_link, draws bars and operator, keeps the APN in a file and gives it to the kernel after a start.
 *
 * BOOT ARGUMENT leo_cell   0 or missing = nothing exists (reading kern.leocell gives have = 0); 1 = questions only; 2 = also data.
 *
 * NEVER HERE   IMEI, IMSI, ICCID, phone number, PIN, cell and area numbers: there is no field for them and there will be none.
 * THE RADIO    is off at every start of the phone. It goes on only by a tap and a confirmed question on the page in Settings (LEO_CELL_RADIO_ASK,
 *              LEO_CELL_RADIO; the kernel takes them from no other program, not even from root) or by a command typed on the serial line.
 *              ip, peer and dns are for setting up the interface: do not write them into logs. */
#ifndef LEO_CELL_ABI_H
#define LEO_CELL_ABI_H

enum { LEO_CELL_VERSION = 1, LEO_CELL_NAME = 32, LEO_CELL_APN_MAX = 64, LEO_CELL_LOGIN_MAX = 32, LEO_CELL_MTU = 1500 };

/* have */
enum { LEO_CELL_CAN_ASK = 1, LEO_CELL_CAN_DATA = 2, LEO_CELL_CAN_RADIO = 4 /* RADIO_ASK, RADIO and TEST are there */ };
/* asked: how the last round of questions went */
enum { LEO_CELL_ASK_NEVER, LEO_CELL_ASK_NOW, LEO_CELL_ASK_DONE, LEO_CELL_ASK_FAILED };
enum { LEO_CELL_RADIO_UNKNOWN, LEO_CELL_RADIO_ON, LEO_CELL_RADIO_OFF };
/* NEEDS_PIN: this driver enters no PIN. The lock has to be taken off the SIM in another phone. */
enum { LEO_CELL_SIM_UNKNOWN, LEO_CELL_SIM_NONE, LEO_CELL_SIM_READY, LEO_CELL_SIM_NEEDS_PIN, LEO_CELL_SIM_NEEDS_PUK, LEO_CELL_SIM_BUSY, LEO_CELL_SIM_REFUSED };
/* voice, data */
enum { LEO_CELL_REG_UNKNOWN, LEO_CELL_REG_NONE, LEO_CELL_REG_SEARCHING, LEO_CELL_REG_HOME, LEO_CELL_REG_ROAMING, LEO_CELL_REG_DENIED };
enum { LEO_CELL_ACCESS_NONE, LEO_CELL_ACCESS_GSM, LEO_CELL_ACCESS_EDGE, LEO_CELL_ACCESS_3G, LEO_CELL_ACCESS_HSPA };
enum { LEO_CELL_LINK_DOWN, LEO_CELL_LINK_DIALLING, LEO_CELL_LINK_LOGIN, LEO_CELL_LINK_UP, LEO_CELL_LINK_CLOSING, LEO_CELL_LINK_WAITING /* tries again */ };
/* link_error: why there is no connection */
enum { LEO_CELL_E_NONE, LEO_CELL_E_NO_MODEM, LEO_CELL_E_RADIO_OFF, LEO_CELL_E_SIM, LEO_CELL_E_NOT_REGISTERED, LEO_CELL_E_ROAMING, LEO_CELL_E_NO_APN,
	LEO_CELL_E_DIAL, LEO_CELL_E_PPP, LEO_CELL_E_LOGIN, LEO_CELL_E_NO_ADDRESS, LEO_CELL_E_LOST };

/* verdict: what the last test found; numbers stay, new ones at the end. NO_SIM_OFF: the radio is off, so the card may have no power */
enum { LEO_CELL_V_NONE, LEO_CELL_V_NO_MODEM, LEO_CELL_V_OPERATOR_LOCK, LEO_CELL_V_PIN, LEO_CELL_V_PUK, LEO_CELL_V_NO_SIM, LEO_CELL_V_NO_SIM_OFF,
	LEO_CELL_V_READY_OFF, LEO_CELL_V_ALL, LEO_CELL_V_CALLS, LEO_CELL_V_DATA, LEO_CELL_V_DENIED, LEO_CELL_V_SEARCHING, LEO_CELL_V_NO_SIGNAL,
	LEO_CELL_V_ON_FAILED, LEO_CELL_V_OFF_FAILED, LEO_CELL_V_STAYS_OFF, LEO_CELL_V_END };

struct leo_cell_state {                 /* sysctl kern.leocell, read by anybody. Reading asks the modem nothing and never waits. */
	unsigned int version, have;
	unsigned int asked;                 /* LEO_CELL_ASK_... */
	int age;                            /* seconds since the last answers, -1 = none yet. Old answers are not cleared: look at age */
	unsigned int radio, sim, voice, data, access;
	int signal;                         /* dBm, 0 = none measured */
	unsigned int bars;                  /* 0..5 for the status bar */
	char carrier[LEO_CELL_NAME];        /* name of the network as the modem says it, "" = none */
	unsigned int link, link_error;
	unsigned int link_seconds;          /* connected since */
	unsigned int link_count;            /* goes up with every new connection: address and DNS have to be read again */
	unsigned char ip[4], peer[4], dns[2][4]; /* in the order they are written; all 0 = none. Only with link = UP */
	unsigned int mtu;
	unsigned int in_kb, out_kb;         /* since the start of the phone */
	unsigned int apn_set;               /* 1 = the kernel has an APN */
	unsigned int data_wanted, roaming_allowed; /* as last set */
	unsigned int verdict, testing;      /* LEO_CELL_V_...; 1 = a test runs or waits */
	unsigned int radio_allowed;         /* 1 = the person has switched the radio on in this start of the phone */
	unsigned int plane;                 /* airplane mode as leo-cell said it last */
	unsigned int ticket;                /* only in the answer to the page's own RADIO_ASK, else 0 */
	unsigned int spare[3];
};

/* Written by root only. A wrong version, key or value is refused (EINVAL) and changes nothing. No call waits for the modem. */
enum {
	LEO_CELL_ASK = 1,                   /* value: 1 = ask once now; 10..600 = ask every so many seconds; 0 = stop asking */
	LEO_CELL_APN,                       /* apn, user, password; value 0. Letters, digits, . - _ @ + only; apn "" = forget. Kept until power off */
	LEO_CELL_DATA,                      /* value: 1 = connect and stay connected, 0 = disconnect. Refused without leo_cell=2 */
	LEO_CELL_ROAMING,                   /* value: 1 = data also when roaming. 0 at every start */
	LEO_CELL_PLANE,                     /* value: 1 = airplane mode: data_wanted becomes 0, radio off. 0 = only notes that the plane is gone:
	                                     * the radio stays off until the person switches it on. Refused without leo_cell=2 */
	/* The next three only from the page in Settings (Preferences, the normal user) */
	LEO_CELL_TEST,                      /* value: 1 = all questions once, then verdict. Up to two minutes; testing says so */
	LEO_CELL_RADIO_ASK,                 /* value: 1 = the question is on the screen; the answer has the ticket. Refused in airplane mode */
	LEO_CELL_RADIO,                     /* value: 0 = off, always; the ticket = on: within 60 s, same process, once */
	LEO_CELL_KEYS_END
};
struct leo_cell_set {
	unsigned int version, key, value;
	char apn[LEO_CELL_APN_MAX], user[LEO_CELL_LOGIN_MAX], password[LEO_CELL_LOGIN_MAX]; /* with a 0 at the end */
};

#ifdef KERNEL
/* The packets. One receiver: the interface of the iOS side. */
struct leo_cell_link {
	unsigned int up;                    /* 1 = take address and send, 0 = the connection is gone */
	unsigned char ip[4], peer[4], dns[2][4];
	unsigned int mtu;
};
struct leo_cell_net {
	void *context;
	void (*link)(void *context, const struct leo_cell_link *link);      /* if a connection is up already at attach: soon after it */
	void (*input)(void *context, const unsigned char *ip, unsigned int bytes); /* one IPv4 packet, version and length checked; copy it before returning */
};
#ifdef __cplusplus
extern "C" {
#endif
/* link and input come from the cell thread of the modem side: a normal kernel thread, interrupts on, none of its locks held; they may take a mutex
 * and allocate, they must not wait long and must not call attach. */
int ios6leo_cell_attach(const struct leo_cell_net *net);                /* 0 = taken (the struct is copied); -1 = leo_cell is not 2, or there is one already */
/* One whole IPv4 packet, 20..mtu bytes, in one piece. Copies it and returns at once; from any thread, not from an interrupt.
 * 0 = taken, 1 = queue full (drop it, TCP sends again), -1 = no connection. */
int ios6leo_cell_output(const unsigned char *ip, unsigned int bytes);
/* sysctl kern.leocell (kern_exec.c, made by the modem side) */
int ios6leo_cell_set(const struct leo_cell_set *s);
int ios6leo_cell_page(const struct leo_cell_set *s, int pid, unsigned int *ticket); /* the caller has checked that it is the page */
void ios6leo_cell_state(struct leo_cell_state *s);
#ifdef __cplusplus
}
#endif
#endif
#endif
