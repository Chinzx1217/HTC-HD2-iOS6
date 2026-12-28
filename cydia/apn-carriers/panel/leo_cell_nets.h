/* sysctl kern.leocellnets: look for networks and choose one. Own code. No number of the SIM or the phone in it; `number` is that of the network. */
#ifndef LEO_CELL_NETS_H
#define LEO_CELL_NETS_H
enum { LEO_NETS_VERSION = 1, LEO_NETS_MAX = 12 };
enum { LEO_NETS_NONE, LEO_NETS_SEARCHING, LEO_NETS_DONE, LEO_NETS_FAILED };             /* state */
enum { LEO_PICK_AUTO, LEO_PICK_TRYING, LEO_PICK_OK, LEO_PICK_REFUSED };                 /* pick; REFUSED = back to automatic */
enum { LEO_NET_UNKNOWN, LEO_NET_FREE, LEO_NET_CURRENT, LEO_NET_FORBIDDEN };             /* status */
enum { LEO_NETS_SCAN = 1, LEO_NETS_PICK, LEO_NETS_AUTO, LEO_NETS_FORGET };              /* what; FORGET = the page is left */
struct leo_net { unsigned int status, access; char name[32], number[8]; };              /* access: 0 = GSM, 2 = 3G */
struct leo_cell_nets { unsigned int version, state, round, pick, count, spare[3]; char picked[8]; struct leo_net net[LEO_NETS_MAX]; };
struct leo_cell_nets_order { unsigned int version, what; char number[8]; };             /* number: only with PICK, 5 or 6 digits */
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
