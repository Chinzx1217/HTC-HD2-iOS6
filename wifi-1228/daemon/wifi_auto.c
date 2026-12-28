#include "wifi_auto.h"
enum { WAIT, SCAN, CHOOSE };
/* between two looks while nothing is found; only while the screen is lit, and from the front again each time it comes on */
static const unsigned short waits[] = { 30, 60, 120, 300 };

int leo_auto_same(const struct leo_auto_name *a, const struct leo_auto_name *b)
{
	if (!a->len || a->len != b->len) return 0;
	for (unsigned i = 0; i < a->len; ++i) if (a->ssid[i] != b->ssid[i]) return 0;
	return 1;
}

static void rest(struct leo_auto *a, const struct leo_auto_name *n, unsigned long long until)
{
	int at = 0;
	for (int i = 0; i < LEO_AUTO_BAD; ++i) {
		if (leo_auto_same(&a->bad[i], n)) { at = i; break; }
		if (a->bad_until[i] < a->bad_until[at]) at = i;
	}
	a->bad[at] = *n;
	a->bad_until[at] = until;
}

static int allowed(const struct leo_auto *a, const struct leo_auto_name *n, unsigned long long now)
{
	if (now < a->left_until && leo_auto_same(&a->left, n)) return 0;
	for (int i = 0; i < LEO_AUTO_BAD; ++i) if (now < a->bad_until[i] && leo_auto_same(&a->bad[i], n)) return 0;
	return 1;
}

/* the former network if it is there, else the strongest saved one */
static int pick(const struct leo_auto *a, unsigned long long now, const struct leo_auto_ops *ops, struct leo_auto_name *out)
{
	static struct leo_auto_net saved[LEO_AUTO_SAVED], seen[LEO_AUTO_SEEN];
	int n = ops->saved(saved, LEO_AUTO_SAVED), m = n > 0 ? ops->seen(seen, LEO_AUTO_SEEN) : 0, best = -1, power = 0;
	for (int i = 0; i < m; ++i)
		for (int k = 0; k < n; ++k) {
			if (saved[k].secure != seen[i].secure || !leo_auto_same(&saved[k].name, &seen[i].name) || !allowed(a, &saved[k].name, now)) continue;
			int p = seen[i].rssi + (leo_auto_same(&saved[k].name, &a->here) ? 1000 : 0);
			if (best < 0 || p > power) { best = k; power = p; }
		}
	if (best >= 0) *out = saved[best].name;
	return best >= 0;
}

/* a saved network that the driver does not look for by itself */
static int another(const struct leo_auto_ops *ops, const struct leo_auto_name *own)
{
	static struct leo_auto_net saved[LEO_AUTO_SAVED];
	int n = ops->saved(saved, LEO_AUTO_SAVED);
	for (int k = 0; k < n; ++k) if (!leo_auto_same(&saved[k].name, own)) return 1;
	return 0;
}

void leo_auto_step(struct leo_auto *a, const struct leo_auto_in *in, const struct leo_auto_ops *ops)
{
	unsigned long long now = in->now;
	if (!in->lit || in->off) {              /* dark: the driver leaves the network by itself and is back when the screen comes on */
		a->away = a->phase = a->tried = 0;
		a->trying.len = 0;
		return;
	}
	if (in->state == LEO_AUTO_CONNECTED) {
		if (in->name.len && !leo_auto_same(&a->here, &in->name)) {
			if (a->here.len && !leo_auto_same(&a->trying, &in->name)) { a->left = a->here; a->left_until = now + LEO_AUTO_LEFT; }
			a->here = in->name;
		}
		a->away = a->phase = a->tried = 0;
		a->trying.len = 0;
		return;
	}
	if (!a->away) {
		int hand = in->name.len && !leo_auto_same(&in->name, &a->here) && !leo_auto_same(&in->name, &in->own);
		a->away = 1;
		a->round = 0;
		a->phase = WAIT;
		a->next = now + (hand ? LEO_AUTO_HAND : a->here.len ? LEO_AUTO_GRACE : LEO_AUTO_START);
	} else if (in->name.len && !leo_auto_same(&in->name, &a->wanted) && !leo_auto_same(&in->name, &a->trying) &&
	           !leo_auto_same(&in->name, &a->here) && !leo_auto_same(&in->name, &in->own)) {
		a->phase = WAIT;                /* not from us: the page */
		a->tried = 0;
		a->trying.len = 0;
		a->next = now + LEO_AUTO_HAND;
	}
	if (in->name.len) a->wanted = in->name;
	if (a->trying.len) {
		if (now < a->until) return;
		rest(a, &a->trying, now + LEO_AUTO_REST);
		a->trying.len = 0;
		a->phase = CHOOSE;              /* the same list may have one more */
	}
	if (a->phase == SCAN) {
		if (now < a->until && (in->scanning || in->generation == a->generation)) return;
		a->phase = CHOOSE;
	}
	if (a->phase == CHOOSE) {
		struct leo_auto_name n;
		a->phase = WAIT;
		if (pick(a, now, ops, &n) && !ops->join(&n)) {
			a->trying = a->wanted = n;
			a->until = now + LEO_AUTO_TRY;
			a->tried = 1;
			return;
		}
		if (a->tried) {
			const struct leo_auto_name *former = in->own.len ? &in->own : &a->here;
			if (former->len && !ops->back(former)) a->wanted = *former;
		}
		a->tried = 0;
		a->next = now + waits[a->round];
		if (a->round + 1 < sizeof waits / sizeof *waits) ++a->round;
		return;
	}
	if (now < a->next) return;
	if (!another(ops, in->own.len ? &in->own : &in->name)) { a->next = now + 60; return; }
	if (ops->scan()) { a->next = now + 5; return; }  /* it is trying its own network just now */
	a->generation = in->generation;
	a->until = now + LEO_AUTO_SCAN;
	a->phase = SCAN;
}
