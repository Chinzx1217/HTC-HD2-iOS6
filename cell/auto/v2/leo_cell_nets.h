/* sysctl kern.leocellnets: look for networks, choose one, 2G / 3G, and why a network refuses. Own code. No number of the SIM or the phone in it;
 * `number` is that of a network. VERSION 2 (28 Dec 2026). */
#ifndef LEO_CELL_NETS_H
#define LEO_CELL_NETS_H
enum { LEO_NETS_VERSION = 2, LEO_NETS_MAX = 12, LEO_NETS_BARRED = 4, LEO_NETS_WHY_MAX = 64 };
enum { LEO_NETS_NONE, LEO_NETS_SEARCHING, LEO_NETS_DONE, LEO_NETS_FAILED };             /* state; also of `asked` */
enum { LEO_PICK_AUTO, LEO_PICK_TRYING, LEO_PICK_OK, LEO_PICK_REFUSED };                 /* pick; REFUSED = back to automatic */
enum { LEO_NET_UNKNOWN, LEO_NET_FREE, LEO_NET_CURRENT, LEO_NET_FORBIDDEN };             /* status */
enum { LEO_NETS_SCAN = 1, LEO_NETS_PICK, LEO_NETS_AUTO, LEO_NETS_FORGET /* the page is left */, LEO_NETS_TYPE, LEO_NETS_WHY, LEO_NETS_START };       /* what */
enum { LEO_NET_ANY = 9 };                                                               /* access of an order: the modem's choice */
/* type and value of TYPE: 3GPP 27.007, AT+WS46. 0 = the modem did not say */
enum { LEO_TYPE_GSM = 12, LEO_TYPE_3G = 22, LEO_TYPE_BOTH = 25 };
enum { LEO_TYPE_IDLE, LEO_TYPE_TRYING, LEO_TYPE_SET, LEO_TYPE_NOT_OFFERED, LEO_TYPE_REFUSED };                                        /* type_state */
/* start: "the SIM starts by itself". value of START: 0 off, 1 on, 2 = not now, the last start ended in a reset of the modem (leo-cell remembers that).
 * NONE = nobody has said anything yet; NEXT = on, but this modem is in reset: from the next start of the phone; NOT_HERE = the kernel has no leo_modem2=2 */
enum { LEO_START_NONE, LEO_START_OFF, LEO_START_WAITING, LEO_START_RUNNING, LEO_START_DONE, LEO_START_FAILED, LEO_START_RESET, LEO_START_HELD, LEO_START_NEXT, LEO_START_NOT_HERE };
struct leo_net { unsigned int status, access; char name[32], number[8]; };              /* access: 0 = GSM, 2 = 3G */
struct leo_cell_nets {
	unsigned int version, state, round, pick, count;
	unsigned int type, type_state, type_wanted;     /* wanted: of the last TYPE order */
	unsigned int asked, cause_kind, cause;          /* WHY: +CREG=3; 0 = the modem did not say. kind 0 = 3GPP 24.008, 1 = the maker's own */
	unsigned int barred_count, start;
	char picked[8], why[LEO_NETS_WHY_MAX];          /* why: the words of AT+CEER */
	char barred[LEO_NETS_BARRED][8];                /* forbidden networks written on the SIM (EF FPLMN), only read */
	struct leo_net net[LEO_NETS_MAX];
};
struct leo_cell_nets_order { unsigned int version, what, access, value; char number[8]; };   /* number, access: with PICK; value: with TYPE and START */
#ifdef KERNEL
#ifdef __cplusplus
extern "C" {
#endif
void ios6leo_cell_nets(struct leo_cell_nets *s);
int ios6leo_cell_nets_order(const struct leo_cell_nets_order *o);
#ifdef __cplusplus
}
#endif
#endif
#endif
