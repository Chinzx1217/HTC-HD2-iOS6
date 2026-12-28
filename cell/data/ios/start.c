#include "start.h"
enum { REST = 10 };
/* 0 = the choice 2G / 3G is closed (28 Dec 2026): it has never run on a real modem, so no order about it is sent, whatever is saved. test_start.c is run with both. */
#ifndef LEO_TYPE_OPEN
#define LEO_TYPE_OPEN 0
#endif

void leo_start_step(struct leo_start_brain *b, const struct leo_cell_nets *n, const struct leo_cell_state *s, const struct leo_start_want *w, int told, int (*order)(unsigned, unsigned))
{
	if (b->rest) --b->rest;
	if (n->version != LEO_NETS_VERSION || !w->known || !told) return;

	/* 2G / 3G: said once each time the radio is on, also "automatic": the modem may have forgotten the choice, or may still hold one from before a restart
	 * (3G only, and then no 2G network is found). The kernel asks the modem first and writes only what is different. */
	if (s->radio == LEO_CELL_RADIO_OFF) b->typed = 0;
	static const unsigned types[3] = { LEO_TYPE_BOTH, LEO_TYPE_3G, LEO_TYPE_GSM };
	unsigned type = types[w->type == 1 || w->type == 2 ? w->type : 0];
	if (LEO_TYPE_OPEN && !b->rest && type != b->typed
		&& s->radio == LEO_CELL_RADIO_ON && s->asked == LEO_CELL_ASK_DONE && s->sim == LEO_CELL_SIM_READY && s->link != LEO_CELL_LINK_UP) {
		if (order(LEO_NETS_TYPE, type)) b->rest = REST; else b->typed = type;
	}

	if (n->start == LEO_START_NOT_HERE) return;
	if (n->start == LEO_START_NONE) {                       /* the first word after a start of the phone */
		if (!b->rest && order(LEO_NETS_START, w->start ? 1 : 0)) b->rest = REST;
		b->begun = 1;
		b->start = w->start;
		return;
	}
	if (!b->begun) { b->begun = 1; b->start = w->start; }   /* only this program was started again */
	if (w->start != b->start && !b->rest) {                 /* moved; mostly the page has told the kernel already */
		int off = n->start == LEO_START_OFF, sleeps = off || n->start == LEO_START_HELD || n->start == LEO_START_RESET || n->start == LEO_START_FAILED;
		if ((w->start ? sleeps : !off) && order(LEO_NETS_START, w->start ? 1 : 0)) b->rest = REST;
		else b->start = w->start;
	}
	/* RESET and FAILED: no second try in this start of the phone unless a person moves the switch; the next start tries again (owner's rule, 28 Dec) */
}
