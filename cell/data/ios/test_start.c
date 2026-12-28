/* PC test of start.c with a small model of the kernel's side (same rules as start.inc) */
#include <stdio.h>
#include <string.h>
#include "start.h"
static int fails, orders, refuse, typeOrders, modemReset;
#define OK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
static struct leo_cell_nets n; static struct leo_cell_state s; static struct leo_start_want w; static struct leo_start_brain b;
static int order(unsigned what, unsigned v)
{
	++orders;
	if (refuse) return -1;
	if (what == LEO_NETS_TYPE) { ++typeOrders; n.type = v; return 0; }
	if (what != LEO_NETS_START || (v == 2 && n.start != LEO_START_NONE)) return -1;
	n.start = v == 2 ? LEO_START_HELD : !v ? LEO_START_OFF : modemReset ? LEO_START_NEXT : LEO_START_DONE;
	return 0;
}
/* the phone is switched on: the kernel and the program are new, the files stay */
static void boot(void) { memset(&n, 0, sizeof n); memset(&s, 0, sizeof s); memset(&b, 0, sizeof b); n.version = LEO_NETS_VERSION; orders = typeOrders = refuse = modemReset = 0; w.known = 1; }
static void run(int seconds, int told) { while (seconds--) leo_start_step(&b, &n, &s, &w, told, order); }

int main(void)
{
	w.start = 1;
	boot(); w.known = 0; run(100, 1); OK(!orders); w.known = 1; run(100, 0); OK(!orders);          /* files not read, airplane mode not told: no word */
	run(100, 1); OK(orders == 1 && n.start == LEO_START_DONE);
	/* off is kept over a start, and on again */
	w.start = 0; run(3, 1); OK(n.start == LEO_START_OFF && orders == 2); boot(); run(100, 1); OK(orders == 1 && n.start == LEO_START_OFF);
	w.start = 1; run(3, 1); OK(n.start == LEO_START_DONE); boot(); run(50, 1); OK(n.start == LEO_START_DONE);
	/* the page was faster: nothing twice, nothing taken back before the file is written */
	n.start = LEO_START_OFF; orders = 0; run(20, 1); OK(!orders); w.start = 0; run(5, 1); OK(!orders && n.start == LEO_START_OFF);
	n.start = LEO_START_DONE; run(20, 1); OK(!orders); w.start = 1; run(5, 1); OK(!orders && n.start == LEO_START_DONE);
	/* a reset or no answer: not one more try in this start of the phone, also if leo-cell itself is started again; the switch stays, the next start tries again */
	for (int bad = 0; bad < 2; ++bad) {
		unsigned end = bad ? LEO_START_FAILED : LEO_START_RESET;
		n.start = end; modemReset = !bad; orders = 0; run(5000, 1); OK(!orders && n.start == end && w.start);
		memset(&b, 0, sizeof b); run(5000, 1); OK(!orders && n.start == end);
		boot(); run(100, 1); OK(orders == 1 && n.start == LEO_START_DONE);
	}
	/* off and on again by hand after a reset: the kernel says "from the next start on" */
	n.start = LEO_START_RESET; modemReset = 1; w.start = 0; run(3, 1); w.start = 1; run(3, 1); OK(n.start == LEO_START_NEXT); boot(); run(9, 1); OK(n.start == LEO_START_DONE);
	/* leo-cell alone is started again */
	memset(&b, 0, sizeof b); orders = 0; run(50, 1); OK(!orders);
	/* the kernel refuses: no flood. A kernel without leo_modem2=2, or without the sysctl: never a word */
	boot(); refuse = 1; run(100, 1); OK(orders <= 11); boot(); n.start = LEO_START_NOT_HERE; run(100, 1); OK(!orders); boot(); n.version = 0; run(100, 1); OK(!orders);
#if !LEO_TYPE_OPEN
	/* closed: never a word about 2G / 3G, whatever is saved */
	for (w.type = 0; w.type < 3; ++w.type) { boot(); s.radio = LEO_CELL_RADIO_ON; s.asked = LEO_CELL_ASK_DONE; s.sim = LEO_CELL_SIM_READY; run(500, 1); s.radio = LEO_CELL_RADIO_OFF; run(5, 1); s.radio = LEO_CELL_RADIO_ON; run(500, 1); OK(!typeOrders && orders == 1); }
#else
	/* 2G / 3G: once each time the radio is on */
	boot(); s.radio = LEO_CELL_RADIO_ON; s.asked = LEO_CELL_ASK_DONE; s.sim = LEO_CELL_SIM_READY; run(100, 1); OK(typeOrders == 1 && n.type == 25); typeOrders = 0;
	w.type = 2; run(5, 1); OK(typeOrders == 1 && n.type == 12); w.type = 1; run(5, 1); OK(typeOrders == 2 && n.type == 22); w.type = 0; run(5, 1); OK(typeOrders == 3 && n.type == 25); w.type = 2; boot(); run(50, 1); OK(!typeOrders);   /* radio off */
	s.radio = LEO_CELL_RADIO_ON; s.asked = LEO_CELL_ASK_DONE; run(5, 1); OK(!typeOrders); s.sim = LEO_CELL_SIM_READY; run(5, 1); OK(typeOrders == 1);
	/* a call to a restarted modem, or airplane mode: said again, once; not while the state is only unknown */
	run(500, 1); OK(typeOrders == 1); s.radio = LEO_CELL_RADIO_UNKNOWN; run(5, 1); s.radio = LEO_CELL_RADIO_ON; run(5, 1); OK(typeOrders == 1);
	s.radio = LEO_CELL_RADIO_OFF; run(5, 1); OK(typeOrders == 1); s.radio = LEO_CELL_RADIO_ON; run(50, 1); OK(typeOrders == 2 && n.type == 12);
	/* never while a data connection is up */
	s.radio = LEO_CELL_RADIO_OFF; run(2, 1); s.radio = LEO_CELL_RADIO_ON; s.link = LEO_CELL_LINK_UP; run(50, 1); OK(typeOrders == 2); s.link = LEO_CELL_LINK_DOWN; run(2, 1); OK(typeOrders == 3);
#endif
	puts(fails ? "FAILED" : "PASSED");
	return fails != 0;
}
