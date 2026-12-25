/* Calls and messages over AT commands (3GPP 27.007 and 27.005): what is said to the modem, what its lines mean, what the iOS side sees.
 * No kernel calls in here: the same file runs on the PC against a made-up modem (test\test_calls.cpp). Own code.
 *
 * One thread calls leo_calls_step(), leo_calls_feed() and leo_calls_line(). leo_calls_set(), leo_calls_look() and leo_calls_allow() may come
 * from any other. `now`, the orders and the box are only touched under io.lock.
 *
 * Rules kept here, not in the callers:
 *   ATD<number>; and AT+CMGS only with mode 2 and an unused, not expired yes (leo_calls_allow, typed by a person); one yes = one of them.
 *   A message is never sent twice by itself. No AT+CFUN, no PIN, no number of the phone or the SIM is asked for.
 *   Nothing in here prints. Buffers that held a number or a text are wiped. */
#ifndef LEO_CALLS_H
#define LEO_CALLS_H
#include "leo_call_abi.h"

/* the first seven as in IOS6LeoModem.h and IOS6LeoCell.h */
enum { LEO_AT_OK, LEO_AT_ERROR, LEO_AT_CME, LEO_AT_TIMEOUT, LEO_AT_CHANNEL, LEO_AT_CONNECT, LEO_AT_GONE, LEO_AT_CANCELLED, LEO_AT_WAITS = -1 };
enum { LEO_CALLS_LINE = 2 * LEO_SMS_PDU + 16, LEO_CALLS_BOX = 256 /* more than a SIM has places */, LEO_CALLS_TONES = 32, LEO_CALLS_NEWS = 16, LEO_CALLS_TRIES = 6 };

struct leo_calls_io {
	void *context;
	int (*send)(void *context, const unsigned char *bytes, unsigned n);  /* 0 = the modem has them */
	int (*pump)(void *context);                     /* gives what came to leo_calls_feed(); below 0 = the channel is gone */
	void (*nap)(void *context, unsigned ms);
	unsigned long long (*ms)(void *context);        /* since the start, never 0 */
	void (*lock)(void *context), (*unlock)(void *context);
	void (*wake)(void *context);                    /* an order came: step soon. Called with the lock held */
};
struct leo_calls_seen { unsigned char id, state, incoming; char number[LEO_CALL_NUMBER]; };
struct leo_calls {
	struct leo_calls_io io;
	unsigned mode;                                  /* leo_call */
	struct leo_call_state now;                      /* lock */
	struct leo_call_set want;                       /* lock: number of DIAL, parts of SMS_SEND */
	unsigned orders;                                /* lock: 1 << key */
	char tones[LEO_CALLS_TONES]; unsigned tone_in, tone_out;     /* lock */
	unsigned char gone[32];                         /* lock: indexes to delete, one bit each */
	unsigned long long allowed;                     /* lock: until, 0 = no */
	struct leo_sms_raw box[LEO_CALLS_BOX]; unsigned box_in, box_out, lost;   /* lock */
	/* only the thread */
	char line[LEO_CALLS_LINE]; unsigned length; int too_long, prompt;
	const char *command; int result, code, dials;
	int pdu_next; struct leo_sms_raw head;          /* the next line is a PDU */
	struct leo_calls_seen seen[LEO_CALL_MAX]; unsigned seen_count;
	int clcc;                                       /* 0 not tried, 1 works, 2 does not exist */
	int clcc_bad;                                   /* refused in a row */
	int prepared, sms_ready, look, scan, by_one, silent;   /* silent = commands in a row without any answer */
	unsigned long long scan_at;                     /* not before */
	unsigned news[LEO_CALLS_NEWS], news_count;
	unsigned long long rang, dialled, looked, ended_at, prepared_at, scanned, hung_at, since[LEO_CALL_MAX];
	unsigned hang_tries, end_hint; int hanging;
};

static inline void leo_calls_wipe(void *p, unsigned n) { volatile unsigned char *b = (volatile unsigned char *)p; while (n--) *b++ = 0; }
static inline void leo_calls_copy(void *to, const void *from, unsigned n) { unsigned char *a = (unsigned char *)to; const unsigned char *b = (const unsigned char *)from; while (n--) *a++ = *b++; }
static inline int leo_calls_equal(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
/* behind the prefix and spaces, or 0 */
static inline const char *leo_calls_after(const char *s, const char *prefix) { while (*prefix) if (*s++ != *prefix++) return 0; while (*s == ' ') s++; return s; }
static inline unsigned leo_calls_number(const char **s) { unsigned v = 0; while (**s >= '0' && **s <= '9') { if (v < 100000) v = v * 10 + (unsigned)(**s - '0'); (*s)++; } return v; }
/* the field n (0 = first), commas in quotes do not count */
static inline const char *leo_calls_field(const char *s, unsigned n)
{
	int quoted = 0;
	while (n && *s) { if (*s == '"') quoted = !quoted; else if (*s == ',' && !quoted) n--; s++; }
	while (*s == ' ') s++;
	return s;
}
/* A quoted number. Anything but + in front and digits, * and # makes it "not known". */
static inline void leo_calls_quoted(const char *s, char out[LEO_CALL_NUMBER], const char *kind)
{
	unsigned n = 0;
	leo_calls_wipe(out, LEO_CALL_NUMBER);
	if (*s++ != '"') return;
	if (*s == '+') { out[n++] = '+'; s++; }
	else if (kind[0] == '1' && kind[1] == '4' && kind[2] == '5' && *s >= '0' && *s <= '9') out[n++] = '+';  /* type 145 = international */
	while (*s && *s != '"') {
		if (n + 1 >= LEO_CALL_NUMBER || !((*s >= '0' && *s <= '9') || *s == '*' || *s == '#')) { leo_calls_wipe(out, LEO_CALL_NUMBER); return; }
		out[n++] = *s++;
	}
	if (n == 1 && out[0] == '+') out[0] = 0;
}
static inline int leo_calls_dialable(const char *s)
{
	unsigned n = 0;
	if (*s == '+') s++;
	while (s[n]) { if (s[n] < '0' || s[n] > '9' || ++n > 20) return 0; }
	return n > 0;
}

/* ---- what the iOS side sees; all with the lock held ---- */
static inline void leo_calls_changed(struct leo_calls *m) { m->now.change++; }
static inline int leo_calls_alive(const struct leo_calls *m)
{
	int i, n = 0;
	for (i = 0; i < LEO_CALL_MAX; i++) if (m->now.call[i].state != LEO_CALL_NONE && m->now.call[i].state != LEO_CALL_ENDED) n++;
	return n;
}
static inline int leo_calls_find(const struct leo_calls *m, unsigned state)
{
	int i;
	for (i = 0; i < LEO_CALL_MAX; i++) if (m->now.call[i].state == state) return i;
	return -1;
}
/* Is sound wanted? While it rings here: no, that is iOS's own ringing tone. While it rings there: yes, the network's tone comes over the voice path. */
static inline int leo_calls_talks(const struct leo_calls *m)
{
	int i;
	for (i = 0; i < LEO_CALL_MAX; i++) if (m->now.call[i].state >= LEO_CALL_DIALLING && m->now.call[i].state <= LEO_CALL_HELD) return 1;
	return 0;
}
static inline void leo_calls_end(struct leo_calls *m, int i, unsigned why)
{
	struct leo_call *c = &m->now.call[i];
	if (!why) why = m->hanging ? (unsigned)LEO_CALL_END_NORMAL : c->incoming && !m->since[i] ? (unsigned)LEO_CALL_END_MISSED : m->end_hint ? m->end_hint : (unsigned)LEO_CALL_END_NORMAL;
	c->state = LEO_CALL_ENDED;
	m->since[i] = 0;
	m->ended_at = m->io.ms(m->io.context);
	m->now.ended = why;
	leo_calls_changed(m);
}
static inline int leo_calls_place(struct leo_calls *m)
{
	int i = leo_calls_find(m, LEO_CALL_NONE);
	if (i < 0) i = leo_calls_find(m, LEO_CALL_ENDED);
	if (i >= 0) { leo_calls_wipe(&m->now.call[i], sizeof(m->now.call[i])); m->since[i] = 0; }
	return i;
}
static inline void leo_calls_becomes(struct leo_calls *m, int i, unsigned state)
{
	if (m->now.call[i].state == state) return;
	if (state == LEO_CALL_ACTIVE && !m->since[i]) m->since[i] = m->io.ms(m->io.context);
	m->now.call[i].state = (unsigned char)state;
	leo_calls_changed(m);
}
static inline int leo_calls_ring(struct leo_calls *m)            /* the call that rings here, a new one if need be */
{
	int i = leo_calls_find(m, LEO_CALL_INCOMING);
	if (i >= 0 || leo_calls_alive(m)) return i;
	i = leo_calls_place(m);
	if (i < 0) return i;
	m->now.call[i].incoming = 1;
	m->now.ended = LEO_CALL_END_NONE;
	m->end_hint = 0;
	leo_calls_becomes(m, i, LEO_CALL_INCOMING);
	return i;
}

/* ---- lines ---- */
static inline int leo_calls_hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1; }
static inline void leo_calls_pdu(struct leo_calls *m, const char *line)
{
	struct leo_sms_raw *r = &m->head;
	unsigned n = 0;
	int a, b;
	for (; line[0]; line += 2, n++) {
		if (n >= LEO_SMS_PDU || (a = leo_calls_hex(line[0])) < 0 || (b = leo_calls_hex(line[1])) < 0) { n = 0; break; }
		r->pdu[n] = (unsigned char)(a << 4 | b);
	}
	r->bytes = (unsigned char)n;
	if (n && r->stat <= LEO_SMS_READ) {
		m->io.lock(m->io.context);
		if (m->box_in - m->box_out < LEO_CALLS_BOX) m->box[m->box_in++ % LEO_CALLS_BOX] = *r; else m->lost++;
		m->io.unlock(m->io.context);
	}
	leo_calls_wipe(r, sizeof(*r));
}
/* One line of the modem, without its end. 1 = it was for us. Also given the lines that came while others used the channel. */
static inline int leo_calls_line(struct leo_calls *m, const char *line)
{
	const char *p;
	int i;
	if (m->pdu_next) { m->pdu_next = 0; leo_calls_pdu(m, line); return 1; }
	if ((p = leo_calls_after(line, "+CLCC:"))) {                   /* id,direction,state,mode,multiparty[,"number",type..] */
		static const unsigned char state[6] = { LEO_CALL_ACTIVE, LEO_CALL_HELD, LEO_CALL_DIALLING, LEO_CALL_RINGS_THERE, LEO_CALL_INCOMING, LEO_CALL_WAITING };
		const char *d = leo_calls_field(p, 1), *s = leo_calls_field(p, 2), *v = leo_calls_field(p, 3);
		if (m->seen_count < LEO_CALL_MAX && *s >= '0' && *s <= '5' && *v == '0') {     /* 0 = voice; a data connection is not a call */
			struct leo_calls_seen *c = &m->seen[m->seen_count++];
			c->id = (unsigned char)leo_calls_number(&p);
			c->incoming = *d == '1';
			c->state = state[*s - '0'];
			leo_calls_quoted(leo_calls_field(v, 2), c->number, leo_calls_field(v, 3));
		}
		return 1;
	}
	if (leo_calls_equal(line, "RING") || leo_calls_equal(line, "2") || leo_calls_after(line, "+CRING:")) {
		if ((p = leo_calls_after(line, "+CRING:")) && !leo_calls_after(p, "VOICE")) return 1;
		m->rang = m->io.ms(m->io.context);
		m->look = 1;
		m->io.lock(m->io.context);
		(void)leo_calls_ring(m);
		m->io.unlock(m->io.context);
		return 1;
	}
	if ((p = leo_calls_after(line, "+CLIP:")) || (p = leo_calls_after(line, "+CCWA:"))) {
		char number[LEO_CALL_NUMBER];
		const int waiting = line[3] == 'W';
		leo_calls_quoted(p, number, leo_calls_field(p, 1));
		m->io.lock(m->io.context);
		i = waiting ? leo_calls_find(m, LEO_CALL_WAITING) : leo_calls_ring(m);
		if (i >= 0) {
			struct leo_call *c = &m->now.call[i];
			const unsigned char hidden = *leo_calls_field(p, 5) == '1';
			if (number[0] && !leo_calls_equal(c->number, number)) { leo_calls_copy(c->number, number, LEO_CALL_NUMBER); leo_calls_changed(m); }
			if (!number[0] && hidden && !c->hidden) { c->hidden = 1; leo_calls_changed(m); }
		}
		m->io.unlock(m->io.context);
		leo_calls_wipe(number, sizeof(number));
		m->look = 1;
		return 1;
	}
	if ((p = leo_calls_after(line, "+CMTI:"))) {                   /* "SM",index */
		p = leo_calls_field(p, 1);
		if (*p >= '0' && *p <= '9') { if (m->news_count < LEO_CALLS_NEWS) m->news[m->news_count++] = leo_calls_number(&p); else m->scan = 1; }
		return 1;
	}
	if ((p = leo_calls_after(line, "+CMGL:"))) {                   /* index,state,[name],length, then the PDU */
		m->head.index = (unsigned short)leo_calls_number(&p);
		p = leo_calls_field(p, 1);
		m->head.stat = (unsigned short)(*p >= '0' && *p <= '9' ? leo_calls_number(&p) : 99);
		return m->pdu_next = 1;
	}
	if ((p = leo_calls_after(line, "+CMGR:"))) {                   /* state,[name],length; the index is the one we asked for */
		m->head.stat = (unsigned short)(*p >= '0' && *p <= '9' ? leo_calls_number(&p) : 99);
		return m->pdu_next = 1;
	}
	if (leo_calls_after(line, "+CMT:")) { m->head.index = 0xffff; m->head.stat = LEO_SMS_NEW; return m->pdu_next = 1; }   /* not asked for, but not to be lost */
	if (leo_calls_after(line, "+CDS:") || leo_calls_after(line, "+CBM:")) { m->head.stat = 99; return m->pdu_next = 1; }
	if ((p = leo_calls_after(line, "+CPMS:"))) {
		if (*p == '"') p = leo_calls_field(p, 1);
		i = (int)leo_calls_number(&p);
		p = leo_calls_field(p, 1);
		m->io.lock(m->io.context);
		if (*p >= '0' && *p <= '9') { const unsigned total = leo_calls_number(&p); if (m->now.sms_used != (unsigned)i || m->now.sms_total != total) { m->now.sms_used = (unsigned)i; m->now.sms_total = total; leo_calls_changed(m); } }
		m->io.unlock(m->io.context);
		return 1;
	}
	i = leo_calls_equal(line, "BUSY") ? LEO_CALL_END_BUSY : leo_calls_equal(line, "NO ANSWER") ? LEO_CALL_END_NO_ANSWER : leo_calls_equal(line, "NO CARRIER") ? LEO_CALL_END_NORMAL : 0;
	if (i) {                                                       /* may be the end of the data connection: the list of calls decides */
		m->io.lock(m->io.context);
		if (leo_calls_alive(m)) {
			if (i != LEO_CALL_END_NORMAL) m->end_hint = (unsigned)i;
			if (m->clcc == 2) for (i = 0; i < LEO_CALL_MAX; i++) if (m->now.call[i].state && m->now.call[i].state != LEO_CALL_ENDED) leo_calls_end(m, i, 0);
		}
		m->io.unlock(m->io.context);
		m->look = 1;
		return 1;
	}
	return 0;
}
static inline int leo_calls_result(struct leo_calls *m, const char *t)
{
	const char *p;
	if (leo_calls_equal(t, "OK") || leo_calls_equal(t, "0")) return LEO_AT_OK;
	if (leo_calls_equal(t, "ERROR") || leo_calls_equal(t, "4")) return LEO_AT_ERROR;
	if ((p = leo_calls_after(t, "+CME ERROR:")) || (p = leo_calls_after(t, "+CMS ERROR:"))) { m->code = *p >= '0' && *p <= '9' ? (int)leo_calls_number(&p) : -1; return LEO_AT_CME; }
	if (!m->dials) return LEO_AT_WAITS;
	if (leo_calls_after(t, "CONNECT") || leo_calls_equal(t, "1")) return LEO_AT_CONNECT;
	if (leo_calls_equal(t, "NO CARRIER") || leo_calls_equal(t, "3") || leo_calls_equal(t, "BUSY") || leo_calls_equal(t, "7") || leo_calls_equal(t, "NO ANSWER") || leo_calls_equal(t, "8") ||
	    leo_calls_equal(t, "NO DIALTONE") || leo_calls_equal(t, "6")) {
		m->end_hint = t[0] == 'B' || t[0] == '7' ? LEO_CALL_END_BUSY : leo_calls_equal(t, "NO ANSWER") || t[0] == '8' ? LEO_CALL_END_NO_ANSWER : LEO_CALL_END_REFUSED;
		return LEO_AT_GONE;
	}
	return LEO_AT_WAITS;
}
static inline void leo_calls_feed(struct leo_calls *m, const unsigned char *b, unsigned n)
{
	while (n--) {
		const char c = (char)*b++;
		if (c != '\r' && c != '\n') {
			if (!m->length && (c == '>' || (m->prompt && c == ' '))) { m->prompt = 1; continue; }   /* "> " has no line end */
			if (m->length < sizeof(m->line) - 1) m->line[m->length++] = c; else m->too_long = 1;
			continue;
		}
		m->line[m->length] = 0;
		if (m->length && m->too_long) { m->pdu_next = 0; leo_calls_wipe(&m->head, sizeof(m->head)); }
		else if (m->length && !(m->command && leo_calls_equal(m->line, m->command))) {
			int r;
			if (m->pdu_next && leo_calls_hex(m->line[0]) < 0 && leo_calls_result(m, m->line) != LEO_AT_WAITS) m->pdu_next = 0;   /* an entry without a PDU */
			r = m->command && m->result == LEO_AT_WAITS && !m->pdu_next ? leo_calls_result(m, m->line) : LEO_AT_WAITS;
			if (r != LEO_AT_WAITS) m->result = r; else (void)leo_calls_line(m, m->line);
		}
		leo_calls_wipe(m->line, m->length + 1);
		m->length = 0;
		m->too_long = 0;
	}
}

/* ---- commands ---- */
static inline int leo_calls_wait(struct leo_calls *m, unsigned ms, int prompt, int stoppable)
{
	const unsigned long long start = m->io.ms(m->io.context);
	for (;;) {
		if (m->io.pump(m->io.context) < 0) return LEO_AT_CHANNEL;
		if (m->result != LEO_AT_WAITS) return m->result;
		if (prompt && m->prompt) return LEO_AT_OK;
		if (stoppable) {
			int stop;
			m->io.lock(m->io.context); stop = (m->orders >> LEO_CALL_HANG & 1) != 0; m->io.unlock(m->io.context);
			if (stop) return LEO_AT_CANCELLED;
		}
		if (m->io.ms(m->io.context) - start >= ms) return LEO_AT_TIMEOUT;
		m->io.nap(m->io.context, 5);
	}
}
static inline int leo_calls_at(struct leo_calls *m, const char *command, unsigned ms, int dials)
{
	unsigned char t[64];
	unsigned n = 0;
	int r;
	while (command[n] && n < sizeof(t) - 1) { t[n] = (unsigned char)command[n]; n++; }
	t[n++] = '\r';
	if (m->io.pump(m->io.context) < 0) return LEO_AT_CHANNEL;      /* what came between two commands is no answer to this one */
	m->command = command; m->result = LEO_AT_WAITS; m->code = -1; m->dials = dials; m->prompt = 0;
	r = m->io.send(m->io.context, t, n) ? LEO_AT_CHANNEL : leo_calls_wait(m, ms, 0, dials);
	leo_calls_wipe(t, sizeof(t));
	m->command = 0; m->dials = 0;
	if (r != LEO_AT_TIMEOUT) m->silent = 0; else if (!dials) m->silent++;
	return r;
}
static inline void leo_calls_write(char *out, const char *head, unsigned v)     /* "head" and a decimal number */
{
	char d[10];
	unsigned n = 0;
	while (*head) *out++ = *head++;
	do d[n++] = (char)('0' + v % 10); while (v /= 10);
	while (n) *out++ = d[--n];
	*out = 0;
}

static inline void leo_calls_prepare(struct leo_calls *m)
{
	int r, a, b;
	m->prepared_at = m->io.ms(m->io.context);
	if (!m->prepared) {
		(void)leo_calls_at(m, "AT+CRC=0", 3000, 0);
		r = leo_calls_at(m, "AT+CLIP=1", 10000, 0);
		if (r == LEO_AT_CHANNEL || r == LEO_AT_TIMEOUT) return;
		m->prepared = 1;
		m->look = 1;
	}
	if (m->sms_ready) return;
	a = leo_calls_at(m, "AT+CMGF=0", 5000, 0);
	(void)leo_calls_at(m, "AT+CPMS=\"SM\",\"SM\",\"SM\"", 10000, 0);
	b = leo_calls_at(m, "AT+CNMI=2,1,0,0,0", 5000, 0);
	if (a == LEO_AT_OK && b == LEO_AT_OK) { m->sms_ready = 1; m->scan = 1; }  /* else: the SIM is not ready, again in a while */
}
static inline void leo_calls_merge(struct leo_calls *m)
{
	const unsigned long long t = m->io.ms(m->io.context);
	unsigned char kept[LEO_CALL_MAX] = { 0, 0, 0 };
	unsigned k;
	int i;
	m->io.lock(m->io.context);
	for (k = 0; k < m->seen_count; k++) {
		struct leo_calls_seen *s = &m->seen[k];
		for (i = 0; i < LEO_CALL_MAX; i++) if (!kept[i] && m->now.call[i].state && m->now.call[i].state != LEO_CALL_ENDED && m->now.call[i].id == s->id) break;
		if (i == LEO_CALL_MAX)                                  /* one that we have made ourselves and that has no number yet */
			for (i = 0; i < LEO_CALL_MAX; i++) if (!kept[i] && m->now.call[i].state && m->now.call[i].state != LEO_CALL_ENDED && !m->now.call[i].id && m->now.call[i].incoming == s->incoming) break;
		if (i == LEO_CALL_MAX) { i = leo_calls_place(m); if (i < 0) continue; m->now.call[i].incoming = s->incoming; m->now.ended = LEO_CALL_END_NONE; }
		m->now.call[i].id = s->id;
		kept[i] = 1;
		if (s->number[0] && !leo_calls_equal(m->now.call[i].number, s->number)) { leo_calls_copy(m->now.call[i].number, s->number, LEO_CALL_NUMBER); leo_calls_changed(m); }
		leo_calls_becomes(m, i, s->state);
	}
	for (i = 0; i < LEO_CALL_MAX; i++) {
		struct leo_call *c = &m->now.call[i];
		if (kept[i] || !c->state || c->state == LEO_CALL_ENDED) continue;
		/* the list can be some moments behind */
		if (!c->id && !m->hanging && !m->end_hint && ((c->incoming && t - m->rang < 1500) || (!c->incoming && t - m->dialled < 4000))) continue;
		leo_calls_end(m, i, 0);
	}
	m->io.unlock(m->io.context);
	leo_calls_wipe(m->seen, sizeof(m->seen));
	m->seen_count = 0;
}
static inline void leo_calls_ask(struct leo_calls *m)
{
	const unsigned long long t = m->io.ms(m->io.context);
	m->look = 0;
	m->looked = t;
	if (m->clcc != 2) {
		int r;
		m->seen_count = 0;
		r = leo_calls_at(m, "AT+CLCC", 5000, 0);
		if (r == LEO_AT_OK) { m->clcc = 1; m->clcc_bad = 0; leo_calls_merge(m); }
		else if ((r == LEO_AT_ERROR || (r == LEO_AT_CME && m->code == 4)) && (!m->clcc || ++m->clcc_bad >= 5)) m->clcc = 2;
		leo_calls_wipe(m->seen, sizeof(m->seen));
		m->seen_count = 0;
	}
	if (m->clcc == 2) {                                            /* only RING tells: it comes every 5 or 6 seconds */
		int i;
		m->io.lock(m->io.context);
		i = leo_calls_find(m, LEO_CALL_INCOMING);
		if (i >= 0 && t - m->rang > 13000) leo_calls_end(m, i, 0);
		m->io.unlock(m->io.context);
	}
}
static inline void leo_calls_hang(struct leo_calls *m)
{
	const unsigned long long t = m->io.ms(m->io.context);
	int ringing, alive, i, r;
	if (m->hang_tries && t - m->hung_at < 1000) return;
	m->io.lock(m->io.context);
	ringing = leo_calls_find(m, LEO_CALL_INCOMING) >= 0;
	alive = leo_calls_alive(m);
	m->io.unlock(m->io.context);
	/* also without a call that we know of: a person who presses "End" is right */
	if ((!alive && m->hang_tries) || m->hang_tries >= LEO_CALLS_TRIES) { m->hanging = 0; m->hang_tries = 0; return; }
	r = leo_calls_at(m, (ringing != 0) == ((m->hang_tries & 1) == 0) ? "ATH" : "AT+CHUP", 5000, 0);
	m->hang_tries++;
	m->hung_at = m->io.ms(m->io.context);
	if (m->clcc == 2 && r == LEO_AT_OK) {
		m->io.lock(m->io.context);
		for (i = 0; i < LEO_CALL_MAX; i++) if (m->now.call[i].state && m->now.call[i].state != LEO_CALL_ENDED) leo_calls_end(m, i, 0);
		m->io.unlock(m->io.context);
	}
	m->look = 1;
}
static inline void leo_calls_dial(struct leo_calls *m, const char *number)
{
	char t[LEO_CALL_NUMBER + 8];
	unsigned n = 3, i;
	int r, k;
	leo_calls_copy(t, "ATD", 3);
	for (i = 0; number[i]; i++) t[n++] = number[i];
	t[n++] = ';';
	t[n] = 0;
	m->end_hint = 0;
	m->dialled = m->io.ms(m->io.context);
	r = leo_calls_at(m, t, 10000, 1);                              /* some modems answer at once, some when it is answered there */
	leo_calls_wipe(t, sizeof(t));
	m->dialled = m->io.ms(m->io.context);
	if (r == LEO_AT_ERROR || r == LEO_AT_CME || r == LEO_AT_GONE || r == LEO_AT_CHANNEL) {
		m->io.lock(m->io.context);
		for (k = 0; k < LEO_CALL_MAX; k++) if (m->now.call[k].state == LEO_CALL_DIALLING) leo_calls_end(m, k, r == LEO_AT_CHANNEL ? (unsigned)LEO_CALL_END_NO_MODEM : r == LEO_AT_GONE ? m->end_hint : (unsigned)LEO_CALL_END_REFUSED);
		m->io.unlock(m->io.context);
	}
	m->look = 1;
}
static inline void leo_calls_send(struct leo_calls *m, const struct leo_call_set *s)
{
	static const char hex[] = "0123456789ABCDEF";
	unsigned char t[2 * LEO_SMS_PDU + 2];
	char command[24];
	unsigned i, k, n, result = LEO_SMS_SEND_DONE;
	for (i = 0; i < s->value; i++) {
		int r;
		leo_calls_write(command, "AT+CMGS=", s->part[i].bytes - 1U);     /* without the service centre, which is the one byte 0 */
		if (m->io.pump(m->io.context) < 0) { result = i ? LEO_SMS_SEND_PARTLY : LEO_SMS_SEND_FAILED; break; }
		m->command = command; m->result = LEO_AT_WAITS; m->code = -1; m->dials = 0; m->prompt = 0;
		for (n = 0; command[n]; n++) t[n] = (unsigned char)command[n];
		t[n++] = '\r';
		r = m->io.send(m->io.context, t, n) ? LEO_AT_CHANNEL : leo_calls_wait(m, 10000, 1, 0);
		if (r == LEO_AT_OK && m->prompt) {
			for (k = n = 0; k < s->part[i].bytes; k++) { t[n++] = (unsigned char)hex[s->part[i].pdu[k] >> 4]; t[n++] = (unsigned char)hex[s->part[i].pdu[k] & 15]; }
			t[n++] = 0x1a;
			m->prompt = 0;
			r = m->io.send(m->io.context, t, n) ? LEO_AT_CHANNEL : leo_calls_wait(m, 60000, 0, 0);
			if (r == LEO_AT_TIMEOUT || r == LEO_AT_CHANNEL) result = LEO_SMS_SEND_UNSURE;
		} else if (r != LEO_AT_CHANNEL) {
			t[0] = 0x1b;                                    /* leave the prompt, if one comes late */
			(void)m->io.send(m->io.context, t, 1);
			r = LEO_AT_ERROR;
		}
		m->command = 0;
		if (r != LEO_AT_OK) { if (result == LEO_SMS_SEND_DONE) result = i ? LEO_SMS_SEND_PARTLY : LEO_SMS_SEND_FAILED; break; }
		m->io.lock(m->io.context); m->now.send_parts = i + 1; leo_calls_changed(m); m->io.unlock(m->io.context);
	}
	leo_calls_wipe(t, sizeof(t));
	m->io.lock(m->io.context); m->now.send = result; leo_calls_changed(m); m->io.unlock(m->io.context);
}
static inline void leo_calls_read(struct leo_calls *m)
{
	char t[24];
	unsigned i;
	if (m->scan && m->io.ms(m->io.context) >= m->scan_at) {
		int r = m->by_one ? LEO_AT_ERROR : leo_calls_at(m, "AT+CMGL=4", 20000, 0);
		m->scan = 0;
		m->scan_at = m->io.ms(m->io.context) + 5000;
		m->scanned = m->io.ms(m->io.context);
		if (r == LEO_AT_OK) m->news_count = 0;                  /* they were among them */
		else if (r == LEO_AT_ERROR || (r == LEO_AT_CME && m->code != 14 && m->code != 314)) {
			unsigned total;
			m->by_one = 1;
			m->io.lock(m->io.context); total = m->now.sms_total; m->io.unlock(m->io.context);
			for (i = 1; i <= total && i <= 255; i++) {
				m->io.lock(m->io.context); r = (m->orders & ~(1U << LEO_CALL_SMS_TAKEN)) != 0; m->io.unlock(m->io.context);
				if (r || m->rang > m->scanned) { m->scan = 1; return; }     /* a person goes first; begins again afterwards */
				m->head.index = (unsigned short)i;
				leo_calls_write(t, "AT+CMGR=", i);
				(void)leo_calls_at(m, t, 5000, 0);
			}
			m->news_count = 0;
		} else m->scan = 1;
		return;
	}
	if (!m->news_count) return;
	m->head.index = (unsigned short)m->news[0];
	leo_calls_write(t, "AT+CMGR=", m->news[0]);
	for (i = 1; i < m->news_count; i++) m->news[i - 1] = m->news[i];
	m->news_count--;
	(void)leo_calls_at(m, t, 10000, 0);
	(void)leo_calls_at(m, "AT+CPMS?", 5000, 0);
}

/* The thread, which owns the AT channel now. usable = the modem has answered. Returns the longest time to the next step in ms. */
static inline unsigned leo_calls_step(struct leo_calls *m, int usable)
{
	unsigned long long t = m->io.ms(m->io.context);
	unsigned orders, i, busy;
	char tone = 0;
	int k;
	struct leo_call_set *w = &m->want;
	m->io.lock(m->io.context);
	if (m->now.ready == LEO_CALL_NOT_WATCHING) { m->io.unlock(m->io.context); return 0xffffffffU; }
	if (!usable) {
		if (m->now.ready != LEO_CALL_NO_MODEM) { m->now.ready = LEO_CALL_NO_MODEM; leo_calls_changed(m); }
		for (k = 0; k < LEO_CALL_MAX; k++) if (m->now.call[k].state && m->now.call[k].state != LEO_CALL_ENDED) leo_calls_end(m, k, LEO_CALL_END_NO_MODEM);
		if (m->now.send == LEO_SMS_SEND_NOW) { m->now.send = LEO_SMS_SEND_FAILED; leo_calls_changed(m); }
		m->orders = 0; m->prepared = m->sms_ready = 0; m->hanging = 0; m->hang_tries = 0;
		leo_calls_wipe(w, sizeof(*w));
		m->io.unlock(m->io.context);
		return 15000;
	}
	m->io.unlock(m->io.context);
	if (!m->prepared || (!m->sms_ready && t - m->prepared_at >= 20000)) leo_calls_prepare(m);
	m->io.lock(m->io.context);
	i = m->prepared ? LEO_CALL_READY : LEO_CALL_STARTING;
	if (m->now.ready != i) { m->now.ready = i; leo_calls_changed(m); }
	orders = m->orders;
	m->orders &= 1U << LEO_CALL_SMS_SEND | 1U << LEO_CALL_DIAL;    /* these two keep their data until they are done */
	if (m->tone_out != m->tone_in) tone = m->tones[m->tone_out++ % LEO_CALLS_TONES];
	m->io.unlock(m->io.context);

	if (orders & 1U << LEO_CALL_HANG) { m->hanging = 1; m->hang_tries = 0; }
	if (orders & 1U << LEO_CALL_DIAL) {
		if (orders & 1U << LEO_CALL_HANG) {                     /* pressed before it went out */
			m->io.lock(m->io.context); k = leo_calls_find(m, LEO_CALL_DIALLING); if (k >= 0) leo_calls_end(m, k, LEO_CALL_END_NORMAL); m->io.unlock(m->io.context);
		} else { m->hanging = 0; leo_calls_dial(m, w->number); }
		m->io.lock(m->io.context); m->orders &= ~(1U << LEO_CALL_DIAL); leo_calls_wipe(w->number, sizeof(w->number)); m->io.unlock(m->io.context);
	}
	if (m->hanging) leo_calls_hang(m);
	else if (orders & 1U << LEO_CALL_ANSWER) {
		int r;
		m->io.lock(m->io.context); k = leo_calls_find(m, LEO_CALL_INCOMING); m->io.unlock(m->io.context);
		if (k >= 0) {
			r = leo_calls_at(m, "ATA", 15000, 1);
			m->io.lock(m->io.context);
			if ((r == LEO_AT_OK || r == LEO_AT_CONNECT) && m->now.call[k].state == LEO_CALL_INCOMING) leo_calls_becomes(m, k, LEO_CALL_ACTIVE);
			m->io.unlock(m->io.context);
			m->look = 1;
		}
	}
	if (orders & 1U << LEO_CALL_HANG_WAITING) { (void)leo_calls_at(m, "AT+CHLD=0", 5000, 0); m->look = 1; }
	if (tone) { char c[] = "AT+VTS=0"; c[7] = tone; (void)leo_calls_at(m, c, 5000, 0); c[7] = 0; }

	t = m->io.ms(m->io.context);
	m->io.lock(m->io.context);
	busy = (unsigned)leo_calls_alive(m);
	i = leo_calls_find(m, LEO_CALL_DIALLING) >= 0 || leo_calls_find(m, LEO_CALL_RINGS_THERE) >= 0 || m->hanging ? 500 : 1000;
	m->io.unlock(m->io.context);
	if (m->prepared && (m->look || (busy && t - m->looked >= i))) leo_calls_ask(m);

	m->io.lock(m->io.context);
	busy = (unsigned)leo_calls_alive(m);
	if (!busy && m->hanging && m->hang_tries) { m->hanging = 0; m->hang_tries = 0; }
	if (!busy) { m->tone_out = m->tone_in; m->now.muted = 0; m->now.out = LEO_CALL_OUT_EAR; }
	for (k = 0; k < LEO_CALL_MAX; k++) if (m->now.call[k].state == LEO_CALL_ENDED && m->io.ms(m->io.context) - m->ended_at >= LEO_CALL_ENDED_MS) { leo_calls_wipe(&m->now.call[k], sizeof(m->now.call[k])); leo_calls_changed(m); }
	m->io.unlock(m->io.context);

	if (orders & 1U << LEO_CALL_SMS_SEND) {
		leo_calls_send(m, w);
		m->io.lock(m->io.context); m->orders &= ~(1U << LEO_CALL_SMS_SEND); leo_calls_wipe(w->part, sizeof(w->part)); m->io.unlock(m->io.context);
	}
	if (orders & 1U << LEO_CALL_SMS_LOOK) m->scan = 1;
	if (m->sms_ready) {
		if (orders & 1U << LEO_CALL_SMS_DELETE) {
			for (i = 1; i < 256; i++) {
				char c[24];
				int yes;
				m->io.lock(m->io.context); yes = m->gone[i >> 3] >> (i & 7) & 1; m->gone[i >> 3] = (unsigned char)(m->gone[i >> 3] & ~(1U << (i & 7))); m->io.unlock(m->io.context);
				if (!yes) continue;
				leo_calls_write(c, "AT+CMGD=", i);
				(void)leo_calls_at(m, c, 10000, 0);
			}
			(void)leo_calls_at(m, "AT+CPMS?", 5000, 0);
		}
		/* reading takes seconds: not while it rings or is being dialled */
		if (!busy || (t - m->rang > 10000 && t - m->dialled > 10000)) leo_calls_read(m);
	}
	m->io.lock(m->io.context);
	i = !m->prepared ? 2000 : m->orders || m->tone_in != m->tone_out || m->look || (m->sms_ready && !busy && m->news_count) ? 20 : m->hanging || busy ? 500 : 1000;
	m->io.unlock(m->io.context);
	return i;
}

/* ---- from any thread ---- */
static inline void leo_calls_allow(struct leo_calls *m)           /* a person has typed yes */
{
	m->io.lock(m->io.context);
	if (m->mode == 2) { m->allowed = m->io.ms(m->io.context) + LEO_CALL_ALLOW_S * 1000ULL; leo_calls_changed(m); }
	m->io.unlock(m->io.context);
}
static inline int leo_calls_use(struct leo_calls *m)              /* lock held; the yes is used up by this */
{
	const int yes = m->mode == 2 && m->allowed && m->io.ms(m->io.context) < m->allowed;
	m->allowed = 0;
	return yes;
}
static inline int leo_calls_set(struct leo_calls *m, const struct leo_call_set *s)
{
	const unsigned v = s->value;
	const int acts = m->mode == 2;
	int r = -1, i;
	unsigned k;
	if (!m->mode || s->version != LEO_CALL_VERSION || s->key < LEO_CALL_WATCH || s->key >= LEO_CALL_KEYS_END) return -1;
	m->io.lock(m->io.context);
	if (s->key != LEO_CALL_WATCH && m->now.ready != LEO_CALL_READY && s->key != LEO_CALL_HANG) { m->io.unlock(m->io.context); return -1; }
	switch (s->key) {
	case LEO_CALL_WATCH:
		if (v > 1 || (!v && leo_calls_alive(m))) break;         /* not in the middle of a call */
		r = 0;
		if (v == (m->now.ready != LEO_CALL_NOT_WATCHING)) break;
		m->now.ready = v ? LEO_CALL_STARTING : LEO_CALL_NOT_WATCHING;
		m->prepared = m->sms_ready = 0;
		leo_calls_changed(m);
		break;
	case LEO_CALL_DIAL:
		for (k = 0; k < LEO_CALL_NUMBER && s->number[k]; k++) ;
		if (!acts || k == LEO_CALL_NUMBER || !leo_calls_dialable(s->number) || leo_calls_alive(m) || m->orders >> LEO_CALL_DIAL & 1) break;
		if (!leo_calls_use(m)) break;
		i = leo_calls_place(m);
		if (i < 0) break;
		leo_calls_copy(m->want.number, s->number, LEO_CALL_NUMBER);
		leo_calls_copy(m->now.call[i].number, s->number, LEO_CALL_NUMBER);
		m->now.ended = LEO_CALL_END_NONE;
		m->orders &= ~(1U << LEO_CALL_HANG);
		leo_calls_becomes(m, i, LEO_CALL_DIALLING);
		r = 0;
		break;
	case LEO_CALL_ANSWER: r = acts && leo_calls_find(m, LEO_CALL_INCOMING) >= 0 ? 0 : -1; break;
	case LEO_CALL_HANG: r = acts ? 0 : -1; break;
	case LEO_CALL_HANG_WAITING: r = acts && leo_calls_find(m, LEO_CALL_WAITING) >= 0 ? 0 : -1; break;
	case LEO_CALL_TONE:
		if (!acts || !((v >= '0' && v <= '9') || v == '*' || v == '#') || leo_calls_find(m, LEO_CALL_ACTIVE) < 0 || m->tone_in - m->tone_out >= LEO_CALLS_TONES) break;
		m->tones[m->tone_in++ % LEO_CALLS_TONES] = (char)v;
		r = 0;
		break;
	case LEO_CALL_MUTE: if (v < 2) { m->now.muted = v; r = 0; leo_calls_changed(m); } break;
	case LEO_CALL_OUT: if (v < 2) { m->now.out = v; r = 0; leo_calls_changed(m); } break;
	case LEO_CALL_LEVEL: if (v < LEO_CALL_LEVELS) { m->now.level = v; r = 0; leo_calls_changed(m); } break;
	case LEO_CALL_SMS_SEND:
		if (!acts || !v || v > LEO_SMS_PARTS || m->now.send == LEO_SMS_SEND_NOW) break;
		for (k = 0; k < v; k++) if (s->part[k].bytes < 10 || s->part[k].bytes > LEO_SMS_PDU || s->part[k].pdu[0] || (s->part[k].pdu[1] & 3) != 1) break;
		if (k < v || !leo_calls_use(m)) break;
		m->want.value = v;
		leo_calls_copy(m->want.part, s->part, sizeof(s->part));
		m->now.send = LEO_SMS_SEND_NOW;
		m->now.send_parts = 0;
		leo_calls_changed(m);
		r = 0;
		break;
	case LEO_CALL_SMS_TAKEN:
		if (!v || v != m->box_out + 1 || m->box_in == m->box_out) break;
		leo_calls_wipe(&m->box[m->box_out % LEO_CALLS_BOX], sizeof(m->box[0]));
		m->box_out++;
		if (m->lost && m->box_in == m->box_out) { m->lost = 0; m->orders |= 1U << LEO_CALL_SMS_LOOK; }   /* there were more than places */
		leo_calls_changed(m);
		r = 0;
		break;
	case LEO_CALL_SMS_LOOK: m->scan_at = 0; r = 0; break;
	case LEO_CALL_SMS_DELETE: if (acts && v && v < 256) { m->gone[v >> 3] = (unsigned char)(m->gone[v >> 3] | 1U << (v & 7)); r = 0; } break;
	}
	if (!r) {
		if (s->key != LEO_CALL_WATCH && s->key != LEO_CALL_TONE && s->key != LEO_CALL_SMS_TAKEN) m->orders |= 1U << s->key;
		m->io.wake(m->io.context);
	}
	m->io.unlock(m->io.context);
	return r;
}
static inline void leo_calls_state(struct leo_calls *m, struct leo_call_state *out)
{
	unsigned long long t;
	int i;
	m->io.lock(m->io.context);
	t = m->io.ms(m->io.context);
	*out = m->now;
	out->version = LEO_CALL_VERSION;
	out->have = LEO_CALL_CAN_WATCH | (m->mode == 2 ? LEO_CALL_CAN_ACT : 0);
	out->allowed_seconds = m->allowed > t ? (unsigned)(m->allowed - t) / 1000U + 1U : 0;
	for (i = 0; i < LEO_CALL_MAX; i++) out->call[i].seconds = m->since[i] ? (unsigned)(t - m->since[i]) / 1000U : 0;
	out->sms_serial = 0;
	if (m->box_in != m->box_out) { out->sms_serial = m->box_out + 1; out->sms = m->box[m->box_out % LEO_CALLS_BOX]; }
	m->io.unlock(m->io.context);
}
#endif
