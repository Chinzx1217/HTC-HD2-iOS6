/* What leo-cell decides. No system calls: test_cell.c runs it on the PC with a model of the modem's state. Own code. */
#include "cell.h"

static int same(const char *a, const char *b)
{
	while (*a && *a == *b) { ++a; ++b; }
	return *a == *b;
}
static void copy(char *to, const char *from, unsigned size)
{
	unsigned i = 0;
	for (; from[i] && i + 1 < size; ++i) to[i] = from[i];
	for (; i < size; ++i) to[i] = 0;
}

/* After a refusal nothing is ordered for a while. */
static int order(struct leo_cell_brain *b, const struct leo_cell_ops *ops, unsigned key, unsigned value)
{
	struct leo_cell_set s = { LEO_CELL_VERSION, key, value, "", "", "" };
	if (b->rest) return -1;
	if (!ops->set(&s)) return 0;
	b->rest = LEO_CELL_REST;
	return -1;
}

void leo_cell_step(struct leo_cell_brain *b, const struct leo_cell_state *s, const struct leo_cell_want *w, int wifi, const struct leo_cell_ops *ops)
{
	int can = (s->have & LEO_CELL_CAN_DATA) != 0;
	if (!b->begun) {
		b->begun = 1;
		b->on_wifi = 1;                         /* most likely it comes in a moment */
		b->every = -1;
		b->patience = LEO_CELL_BOOT;
	}
	if (b->rest) --b->rest;

	/* the connection as it is, first when it is gone: nobody shall be sent into nothing */
	int up = s->link == LEO_CELL_LINK_UP && (s->ip[0] | s->ip[1] | s->ip[2] | s->ip[3]);
	if (b->configured && (!up || s->link_count != b->count)) {
		ops->down();
		b->configured = 0;
	}
	if (up && !b->configured && !ops->up(s)) {
		b->configured = 1;
		b->count = s->link_count;
		b->since = 0;
	} else if (b->configured && ++b->since % LEO_CELL_KEEP == 0) ops->keep(s);

	/* Wi-Fi first */
	if (wifi) { b->without = 0; ++b->with; } else { b->with = 0; ++b->without; }
	if (b->on_wifi && b->without >= b->patience) { b->on_wifi = 0; b->patience = LEO_CELL_GONE; }
	else if (!b->on_wifi && b->with >= LEO_CELL_SURE) b->on_wifi = 1;
	if (b->on_wifi && wifi) b->patience = LEO_CELL_GONE;

	/* airplane mode: disconnected and the radio off. Without the plane the radio stays off, see leo_cell_abi.h */
	if (can && w->plane != b->planed && !order(b, ops, LEO_CELL_PLANE, w->plane ? 1 : 0)) b->planed = w->plane;

	int data = can && w->data && !w->plane && w->apn[0] && !b->on_wifi && !(wifi && !s->data_wanted);
	int every = w->plane ? 0 : data ? LEO_CELL_OFTEN : LEO_CELL_SELDOM;
	if (every != b->every && !order(b, ops, LEO_CELL_ASK, (unsigned)every)) b->every = every;

	if (!b->rest && (!same(w->apn, b->apn) || !same(w->user, b->user) || !same(w->password, b->password) || (w->apn[0] && !s->apn_set))) {
		struct leo_cell_set set = { LEO_CELL_VERSION, LEO_CELL_APN, 0, "", "", "" };
		copy(set.apn, w->apn, sizeof set.apn);
		copy(set.user, w->user, sizeof set.user);
		copy(set.password, w->password, sizeof set.password);
		if (ops->set(&set)) b->rest = LEO_CELL_REST;
		else {
			copy(b->apn, w->apn, sizeof b->apn);
			copy(b->user, w->user, sizeof b->user);
			copy(b->password, w->password, sizeof b->password);
		}
		for (unsigned i = 0; i < sizeof set.password; ++i) ((volatile char *)set.password)[i] = 0;
	}
	if ((s->roaming_allowed != 0) != (w->roaming != 0)) (void)order(b, ops, LEO_CELL_ROAMING, w->roaming ? 1 : 0);
	if (can && (s->data_wanted != 0) != data && (!data || s->apn_set)) (void)order(b, ops, LEO_CELL_DATA, (unsigned)data);
}

/* Only this program was started again if the kernel's count goes on from the one in the file; after a start of the phone it begins at 0. */
int leo_cell_used_start(struct leo_cell_used *u, long long kernel)
{
	if (kernel >= u->now) return 0;
	u->before += u->now;
	u->now = 0;
	return 1;
}
int leo_cell_used_step(struct leo_cell_used *u, long long kernel, int reset, int up)
{
	static int age, was;
	int ended = was && !up;
	was = up;
	++age;
	if (reset != u->reset) {
		u->reset = reset;
		u->before = -kernel;
		u->now = kernel;
		age = 0;
		return 1;
	}
	if (kernel == u->now || !(ended || (age >= LEO_CELL_WRITE && kernel - u->now >= LEO_CELL_WORTH))) return 0;
	u->now = kernel;
	age = 0;
	return 1;
}
