/* leo-phone, the part that decides: which alert is shown, which messages there are. No system calls: the PC test runs the same file.
 * Messages stay on the SIM; the list here is only in memory and is read from the SIM again after a restart (sent ones are then gone). */
#include "leo_phone.h"
extern void *memset(void *, int, __SIZE_TYPE__);
extern void *memmove(void *, const void *, __SIZE_TYPE__);
extern void *memcpy(void *, const void *, __SIZE_TYPE__);

static int order(const struct leo_phone_ops *ops, unsigned key, unsigned value)
{
	static struct leo_call_set s;
	(void)memset(&s, 0, sizeof s);
	s.version = LEO_CALL_VERSION;
	s.key = key;
	s.value = value;
	return ops->set(&s);
}
static unsigned copy(char *to, const char *from, unsigned cap)        /* UTF-8, never cut in the middle of a character */
{
	unsigned n = 0;
	while (from[n] && n + 1 < cap) { to[n] = from[n]; ++n; }
	if (from[n]) while (n && ((unsigned char)from[n] & 0xc0) == 0x80) --n;
	(void)memset(to + n, 0, cap - n);
	return n;
}
static void drop(struct leo_phone *p, unsigned i)
{
	--p->count;
	(void)memmove(p->list + i, p->list + i + 1, (p->count - i) * sizeof p->list[0]);
	(void)memset(p->list + p->count, 0, sizeof p->list[0]);
	++p->change;
}
static struct leo_phone_message *place(struct leo_phone *p)
{
	if (p->count == LEO_PHONE_KEEP) {                     /* the oldest makes room: here, not on the SIM */
		for (unsigned k = 0; k < p->list[0].links; ++k) if (p->list[0].link[k] < 256) p->known[p->list[0].link[k]] = 0;
		drop(p, 0);
	}
	struct leo_phone_message *m = p->list + p->count++;
	(void)memset(m, 0, sizeof *m);
	m->id = ++p->next_id;
	++p->change;
	return m;
}
static struct leo_phone_message *take(struct leo_phone *p, const struct leo_sms_in *in, unsigned stat)
{
	struct leo_phone_message *m = place(p);
	(void)copy(m->who, in->from, sizeof m->who);
	m->year = in->year; m->month = in->month; m->day = in->day; m->hour = in->hour; m->minute = in->minute;
	m->is_new = stat == LEO_SMS_NEW;
	return m;
}
static void from_place(struct leo_phone *p, int s, unsigned stat, const struct leo_phone_ops *ops)
{
	const unsigned have = p->join.slot[s].have, parts = p->join.slot[s].head.parts;
	struct leo_phone_message *m = take(p, &p->join.slot[s].head, stat);
	for (unsigned k = 0; k < parts; ++k) if (have & 2U << k) m->link[m->links++] = p->join.slot[s].index[k]; else m->cut = 1;
	(void)leo_sms_joined(&p->join, s, m->text, sizeof m->text, 1);
	if (m->is_new) ops->tell(m);
}
static void message(struct leo_phone *p, const struct leo_sms_raw *r, unsigned now, const struct leo_phone_ops *ops)
{
	static struct leo_sms_in in;
	unsigned long long sum = 14695981039346656037ULL;
	int whole, s;
	if (r->bytes > LEO_SMS_PDU) return;
	for (unsigned i = 0; i < r->bytes; ++i) sum = (sum ^ r->pdu[i]) * 1099511628211ULL;
	if (r->index < 256) {
		if (p->known[r->index] == sum) return;                /* read again */
		p->known[r->index] = sum;
	}
	if (!leo_sms_deliver(r->pdu, r->bytes, &in) || in.silent || in.data) return;   /* stays on the SIM */
	s = leo_sms_add(&p->join, &in, r->index, now, &whole);
	if (s < 0) {
		struct leo_phone_message *m = take(p, &in, r->stat);
		m->links = 1;
		m->link[0] = r->index;
		(void)copy(m->text, in.text, sizeof m->text);
		if (m->is_new) ops->tell(m);
	} else if (whole) from_place(p, s, r->stat, ops);
	(void)memset(&in, 0, sizeof in);
}

/* ---- recent calls ---- */
int leo_phone_recents_load(struct leo_phone *p, const void *bytes, unsigned n)
{
	static struct leo_phone_recents r;
	const unsigned head = (unsigned)((const char *)r.list - (const char *)&r);
	(void)memset(&r, 0, sizeof r);
	if (n < head || n > sizeof r) return -1;
	(void)memcpy(&r, bytes, n);
	if (r.magic != LEO_PHONE_RECENTS_MAGIC || r.count > LEO_PHONE_RECENTS_KEEP || n != head + r.count * sizeof r.list[0]) return -1;
	for (unsigned i = 0; i < r.count; ++i) {
		const struct leo_phone_recent *c = r.list + i;
		if (!c->id || c->id > r.next_id || c->kind > LEO_PHONE_DECLINED || c->who[sizeof c->who - 1]) return -1;
		for (unsigned k = 0; c->who[k]; ++k) if (!((c->who[k] >= '0' && c->who[k] <= '9') || c->who[k] == '+' || c->who[k] == '*' || c->who[k] == '#')) return -1;
	}
	p->recents = r;
	++p->recents_change;
	return 0;
}
static void forget(struct leo_phone *p, unsigned i)
{
	struct leo_phone_recents *r = &p->recents;
	--r->count;
	(void)memmove(r->list + i, r->list + i + 1, (r->count - i) * sizeof r->list[0]);
	(void)memset(r->list + r->count, 0, sizeof r->list[0]);
}
static void remember(struct leo_phone *p, int i, const struct leo_phone_ops *ops)
{
	struct leo_phone_recents *r = &p->recents;
	p->track[i].on = 0;
	r->magic = LEO_PHONE_RECENTS_MAGIC;
	if (r->count == LEO_PHONE_RECENTS_KEEP) forget(p, 0);
	p->track[i].r.id = ++r->next_id;
	r->list[r->count++] = p->track[i].r;
	(void)memset(p->track + i, 0, sizeof p->track[i]);
	++p->recents_change;
	ops->keep(r);
}
static int differs(const char *a, const char *b) { return a[0] && b[0] && !leo_sms_same(a, b); }
static void recent(struct leo_phone *p, const struct leo_call_state *s, const struct leo_phone_ops *ops)
{
	for (int i = 0; i < LEO_CALL_MAX; ++i) {
		const struct leo_call *c = s->call + i;
		struct leo_phone_recent *r = &p->track[i].r;
		const int alive = c->state != LEO_CALL_NONE && c->state != LEO_CALL_ENDED;
		if (p->track[i].on && (!alive || differs(r->who, c->number) || (r->kind == LEO_PHONE_OUTGOING) == (c->incoming != 0))) {
			if (r->kind != LEO_PHONE_OUTGOING && !p->track[i].talked) r->kind = c->state == LEO_CALL_ENDED && s->ended == LEO_CALL_END_NORMAL ? LEO_PHONE_DECLINED : LEO_PHONE_MISSED;
			remember(p, i, ops);
		}
		if (!alive) continue;
		if (!p->track[i].on) {
			p->track[i].on = 1;
			r->kind = c->incoming ? LEO_PHONE_INCOMING : LEO_PHONE_OUTGOING;
			r->time = ops->clock();
		}
		if (c->number[0]) (void)copy(r->who, c->number, sizeof r->who);
		r->hidden = c->hidden;
		if (c->state == LEO_CALL_ACTIVE) { p->track[i].talked = 1; r->seconds = c->seconds; }
	}
}

static void alert(struct leo_phone *p, int kind, const struct leo_call *c, const struct leo_phone_ops *ops)
{
	if (p->alert == kind) return;
	if (p->alert) ops->no_alert();
	p->alert = kind;
	if (kind == 1) ops->ring(c->number, c->hidden);
	if (kind == 2) ops->talk(c->number);
}
int leo_phone_step(struct leo_phone *p, const struct leo_call_state *s, unsigned now, const struct leo_phone_ops *ops)
{
	const struct leo_call *in = 0, *talks = 0;
	int more = 0;
	if (!p->watching) { p->watching = 1; (void)order(ops, LEO_CALL_WATCH, 1); }     /* once: `call watch off` is respected */
	for (int i = 0; i < LEO_CALL_MAX; ++i) {
		const struct leo_call *c = s->call + i;
		if (c->state == LEO_CALL_INCOMING) in = c;
		else if (c->state >= LEO_CALL_DIALLING && c->state <= LEO_CALL_HELD) talks = c;
	}
	if (!in) { if (p->rings) p->quiet = 0; p->rings = 0; } else if (!p->rings) p->rings = now;
	if (!talks) p->talks = 0; else if (!p->talks) p->talks = now;
	/* the number comes a moment after the first ring */
	if (now >= p->quiet && in && (in->number[0] || in->hidden || now - p->rings >= 2)) alert(p, 1, in, ops);
	else if (now >= p->quiet && !in && talks && now - p->talks >= 3 && now - p->heard >= 3) alert(p, 2, talks, ops);
	else if (p->alert && (p->alert == 1 ? !in : in || !talks || now - p->heard < 3)) alert(p, 0, 0, ops);

	recent(p, s, ops);
	if (s->sms_serial) {
		if (!order(ops, LEO_CALL_SMS_TAKEN, s->sms_serial)) { message(p, &s->sms, now, ops); more = 1; }
	}
	for (int k = 0; k < LEO_SMS_JOINS; ++k)                       /* a part does not come: show what is there */
		if (p->join.slot[k].have && now - p->join.slot[k].since >= 120) from_place(p, k, LEO_SMS_READ, ops);
	if (p->sending && s->send != LEO_SMS_SEND_NOW) {
		for (unsigned i = 0; i < p->count; ++i) if (p->list[i].id == p->sending) { p->list[i].sent = (unsigned char)s->send; ++p->change; }
		p->sending = 0;
	}
	return more;
}

static int send(struct leo_phone *p, const struct leo_phone_ask *a, const struct leo_phone_ops *ops)
{
	static struct leo_call_set s;
	static struct leo_sms_out out[LEO_SMS_PARTS];
	int n = leo_sms_submit(a->number, a->text, ++p->ref & 0xff, out), r;
	if (n < 0) return n;
	(void)memset(&s, 0, sizeof s);
	s.version = LEO_CALL_VERSION;
	s.key = LEO_CALL_SMS_SEND;
	s.value = (unsigned)n;
	for (int i = 0; i < n; ++i) { s.part[i].bytes = out[i].bytes; (void)memcpy(s.part[i].pdu, out[i].pdu, sizeof out[i].pdu); }
	r = ops->set(&s);
	(void)memset(&s, 0, sizeof s);
	(void)memset(out, 0, sizeof out);
	if (r) return LEO_PHONE_REFUSED;
	struct leo_phone_message *m = place(p);
	m->from_us = 1;
	m->sent = LEO_SMS_SEND_NOW;
	(void)copy(m->who, a->number, sizeof m->who);
	(void)copy(m->text, a->text, sizeof m->text);
	p->sending = m->id;
	return 0;
}
int leo_phone_order(struct leo_phone *p, const struct leo_phone_ask *a, unsigned now, const struct leo_phone_ops *ops)
{
	static const unsigned char key[LEO_PHONE_ASKS] = { [LEO_PHONE_ANSWER] = LEO_CALL_ANSWER, [LEO_PHONE_HANG] = LEO_CALL_HANG, [LEO_PHONE_HANG_WAITING] = LEO_CALL_HANG_WAITING,
		[LEO_PHONE_TONE] = LEO_CALL_TONE, [LEO_PHONE_MUTE] = LEO_CALL_MUTE, [LEO_PHONE_OUT] = LEO_CALL_OUT, [LEO_PHONE_LEVEL] = LEO_CALL_LEVEL };
	if (a->version != LEO_PHONE_VERSION || a->what >= LEO_PHONE_ASKS || a->number[sizeof a->number - 1] || a->text[sizeof a->text - 1]) return LEO_PHONE_REFUSED;
	if (a->front) p->heard = now;
	if (a->what == LEO_PHONE_LOOK || a->what == LEO_PHONE_LIST || a->what == LEO_PHONE_RECENTS) return 0;
	if (a->what == LEO_PHONE_SEND) return send(p, a, ops);
	if (a->what == LEO_PHONE_DIAL) {
		static struct leo_call_set s;
		int r;
		(void)memset(&s, 0, sizeof s);
		s.version = LEO_CALL_VERSION;
		s.key = LEO_CALL_DIAL;
		(void)memcpy(s.number, a->number, sizeof s.number);
		r = ops->set(&s);
		(void)memset(&s, 0, sizeof s);
		return r ? LEO_PHONE_REFUSED : 0;
	}
	if (a->what == LEO_PHONE_FORGET) {
		unsigned i = 0;
		while (i < p->recents.count && a->value && p->recents.list[i].id != a->value) ++i;
		if (a->value) { if (i == p->recents.count) return LEO_PHONE_REFUSED; forget(p, i); }
		else while (p->recents.count) forget(p, 0);
		p->recents.magic = LEO_PHONE_RECENTS_MAGIC;
		++p->recents_change;
		ops->keep(&p->recents);
		return 0;
	}
	if (a->what == LEO_PHONE_DELETE || a->what == LEO_PHONE_SEEN) {
		for (unsigned i = 0; i < p->count; ++i) {
			struct leo_phone_message *m = p->list + i;
			if (m->id != a->value) continue;
			if (a->what == LEO_PHONE_SEEN) { if (m->is_new) { m->is_new = 0; ++p->change; } return 0; }
			if (m->id == p->sending) return LEO_PHONE_REFUSED;
			for (unsigned k = 0; k < m->links; ++k) {
				if (m->link[k] >= 256) continue;
				if (order(ops, LEO_CALL_SMS_DELETE, m->link[k])) return LEO_PHONE_REFUSED;
				p->known[m->link[k]] = 0;
			}
			drop(p, i);
			return 0;
		}
		return LEO_PHONE_REFUSED;
	}
	return order(ops, key[a->what], a->value) ? LEO_PHONE_REFUSED : 0;
}
void leo_phone_button(struct leo_phone *p, int yes, unsigned now, const struct leo_phone_ops *ops)
{
	const int kind = p->alert;
	p->alert = 0;
	p->quiet = now + (kind == 1 && yes >= 0 ? 20 : 3);             /* it comes back if the call is still there */
	if (kind == 1 && yes >= 0) (void)order(ops, yes ? LEO_CALL_ANSWER : LEO_CALL_HANG, 0);
	if (kind == 2 && !yes) (void)order(ops, LEO_CALL_HANG, 0);
}
