/* PPP of the phone's side, only what a data call to the modem needs: RFC 1661 LCP, RFC 1662 framing, RFC 1332 IPCP with the DNS
 * options of RFC 1877, RFC 1334 PAP, RFC 1994 CHAP with MD5. No compression of any kind, as in the pppd options of the HD2's Android
 * (noaccomp nopcomp novjccomp noccp). Own code. No kernel calls and no memory allocation: the same text runs in the kernel and in the PC test.
 * One thread uses it. Times are milliseconds from any start.
 * Nothing in here prints: addresses, user and password never reach a log. */
#ifndef LEO_CELL_PPP_H
#define LEO_CELL_PPP_H
#include <stdint.h>
enum { LEO_PPP_DEAD, LEO_PPP_LCP, LEO_PPP_LOGIN, LEO_PPP_IPCP, LEO_PPP_UP, LEO_PPP_TERM };
enum { LEO_PPP_OK, LEO_PPP_E_SILENT, LEO_PPP_E_OPTIONS, LEO_PPP_E_LOGIN, LEO_PPP_E_ADDRESS, LEO_PPP_E_PEER /* the other side ended it */ };
enum { LEO_PPP_MTU = 1500, LEO_PPP_FRAME = LEO_PPP_MTU + 8, LEO_PPP_WIRE = 2 * LEO_PPP_FRAME + 2, LEO_PPP_AGAIN_MS = 3000, LEO_PPP_TRIES = 10,
	LEO_PPP_ADDRESS_TRIES = 25, LEO_PPP_TERM_TRIES = 2, LEO_PPP_LOGIN_MAX = 32 };

struct leo_ppp {
	/* set by the owner before leo_ppp_start */
	void *cookie;
	int (*send)(void *cookie, const uint8_t *wire, uint32_t n);         /* 0 = taken as a whole */
	void (*input)(void *cookie, const uint8_t *ip, uint32_t n);         /* an IPv4 packet, only while UP */
	void (*md5)(uint8_t out[16], uint8_t id, const char *secret, const uint8_t *challenge, uint32_t n);
	uint32_t magic;                                                     /* any number, not 0 */
	char user[LEO_PPP_LOGIN_MAX], password[LEO_PPP_LOGIN_MAX];
	/* result */
	unsigned phase, error;
	uint8_t ip[4], peer[4], dns[2][4];
	uint32_t mtu, bad, frames;
	/* own */
	uint8_t id, tries, terms, naks, ours, theirs, no_magic, no_accm, no_dns, auth;  /* auth: 0 none, 1 PAP, 2 CHAP */
	uint32_t accm, sent_at, rxn;
	uint8_t esc, junk;
	uint8_t rx[LEO_PPP_FRAME], wire[LEO_PPP_WIRE], work[LEO_PPP_FRAME];
};

static uint16_t leo_ppp_fcs(uint16_t f, const uint8_t *p, uint32_t n)
{
	while (n--) {
		unsigned i;
		f ^= *p++;
		for (i = 0; i < 8; i++) f = (uint16_t)(f & 1 ? f >> 1 ^ 0x8408 : f >> 1);
	}
	return f;
}
static uint32_t leo_ppp_put(uint8_t *w, uint32_t at, uint8_t c, uint32_t accm)
{
	if (c == 0x7e || c == 0x7d || (c < 32 && accm >> c & 1)) { w[at++] = 0x7d; c ^= 32; }
	w[at++] = c;
	return at;
}
/* One frame. 0 = the channel took it. */
static int leo_ppp_out(struct leo_ppp *p, unsigned proto, const uint8_t *d, uint32_t n)
{
	const uint32_t accm = proto == 0xc021 ? 0xffffffffU : p->accm;
	uint8_t h[4], t[2];
	uint32_t at = 0, i;
	uint16_t f;
	if (n > LEO_PPP_FRAME - 6) return -1;
	h[0] = 0xff; h[1] = 3; h[2] = (uint8_t)(proto >> 8); h[3] = (uint8_t)proto;
	f = (uint16_t)~leo_ppp_fcs(leo_ppp_fcs(0xffff, h, 4), d, n);
	t[0] = (uint8_t)f; t[1] = (uint8_t)(f >> 8);
	p->wire[at++] = 0x7e;
	for (i = 0; i < 4; i++) at = leo_ppp_put(p->wire, at, h[i], accm);
	for (i = 0; i < n; i++) at = leo_ppp_put(p->wire, at, d[i], accm);
	for (i = 0; i < 2; i++) at = leo_ppp_put(p->wire, at, t[i], accm);
	p->wire[at++] = 0x7e;
	return p->send(p->cookie, p->wire, at);
}
/* A control packet; the body is already in w + 4. */
static void leo_ppp_control(struct leo_ppp *p, unsigned proto, uint8_t code, uint8_t id, uint8_t *w, uint32_t body)
{
	w[0] = code; w[1] = id; w[2] = (uint8_t)((body + 4) >> 8); w[3] = (uint8_t)(body + 4);
	(void)leo_ppp_out(p, proto, w, body + 4);
}
static void leo_ppp_end(struct leo_ppp *p, unsigned error)
{
	if (!p->error) p->error = error;
	p->phase = LEO_PPP_DEAD;
}
static uint32_t leo_ppp_option4(uint8_t *w, uint32_t n, uint8_t type, const uint8_t *v)
{
	unsigned i;
	w[n] = type; w[n + 1] = 6;
	for (i = 0; i < 4; i++) w[n + 2 + i] = v[i];
	return n + 6;
}
static void leo_ppp_request(struct leo_ppp *p, uint32_t now)
{
	uint8_t w[40], v[4];
	uint32_t n = 4;
	p->sent_at = now;
	p->tries++;
	if (p->phase == LEO_PPP_LCP) {
		v[0] = v[1] = v[2] = v[3] = 0;
		if (!p->no_accm) n = leo_ppp_option4(w, n, 2, v);
		v[0] = (uint8_t)(p->magic >> 24); v[1] = (uint8_t)(p->magic >> 16); v[2] = (uint8_t)(p->magic >> 8); v[3] = (uint8_t)p->magic;
		if (!p->no_magic) n = leo_ppp_option4(w, n, 5, v);
		leo_ppp_control(p, 0xc021, 1, ++p->id, w, n - 4);
	} else if (p->phase == LEO_PPP_IPCP) {
		n = leo_ppp_option4(w, n, 3, p->ip);
		if (!(p->no_dns & 1)) n = leo_ppp_option4(w, n, 129, p->dns[0]);
		if (!(p->no_dns & 2)) n = leo_ppp_option4(w, n, 131, p->dns[1]);
		leo_ppp_control(p, 0x8021, 1, ++p->id, w, n - 4);
	} else if (p->phase == LEO_PPP_LOGIN && p->auth == 1) {
		uint8_t a[4 + 2 + 2 * LEO_PPP_LOGIN_MAX];
		uint32_t i, at = 5;
		for (i = 0; p->user[i]; i++) a[at++] = (uint8_t)p->user[i];
		a[4] = (uint8_t)i;
		n = at++;
		for (i = 0; p->password[i]; i++) a[at++] = (uint8_t)p->password[i];
		a[n] = (uint8_t)i;
		leo_ppp_control(p, 0xc023, 1, ++p->id, a, at - 4);
		for (i = 0; i < sizeof(a); i++) a[i] = 0;
	}
}
static void leo_ppp_phase(struct leo_ppp *p, unsigned phase, uint32_t now)
{
	p->phase = phase;
	p->tries = p->naks = 0;
	p->ours = p->theirs = 0;
	leo_ppp_request(p, now);
}
static void leo_ppp_start(struct leo_ppp *p, uint32_t now)
{
	unsigned i;
	p->error = 0; p->id = 0; p->terms = 0; p->no_magic = p->no_accm = p->no_dns = p->auth = 0;
	p->accm = 0xffffffffU; p->rxn = 0; p->esc = p->junk = 0; p->mtu = LEO_PPP_MTU; p->bad = p->frames = 0;
	for (i = 0; i < 4; i++) p->ip[i] = p->peer[i] = p->dns[0][i] = p->dns[1][i] = 0;
	leo_ppp_phase(p, LEO_PPP_LCP, now);
}
/* A polite end. The phase becomes DEAD with the answer, or after two tries without one. */
static void leo_ppp_close(struct leo_ppp *p, uint32_t now)
{
	uint8_t w[4];
	if (p->phase == LEO_PPP_DEAD || p->phase == LEO_PPP_TERM) return;
	p->phase = LEO_PPP_TERM;
	p->terms = 1; p->sent_at = now;
	leo_ppp_control(p, 0xc021, 5, ++p->id, w, 0);
}
static int leo_ppp_zero(const uint8_t *v) { return !(v[0] | v[1] | v[2] | v[3]); }

/* The other side's Configure-Request: what is unknown is rejected, else what is not wanted is answered with a better value, else all is taken. */
static void leo_ppp_asked(struct leo_ppp *p, unsigned proto, const uint8_t *d, uint32_t n)
{
	uint8_t *w = p->work;
	uint32_t at, r = 4, k = 4, i, mtu = p->mtu, accm = 0xffffffffU;
	unsigned auth = 0;
	uint8_t peer[4] = { 0, 0, 0, 0 };
	for (at = 4; at < n; at += d[at + 1]) if (n - at < 2 || d[at + 1] < 2 || d[at + 1] > n - at) { p->bad++; return; }
	for (at = 4; at < n; at += d[at + 1]) {
		const uint8_t *o = d + at;
		const unsigned t = o[0], l = o[1];
		int ok = 0;
		if (proto == 0xc021) {
			if (t == 1 && l == 4) { mtu = (uint32_t)o[2] << 8 | o[3]; ok = mtu >= 576; if (mtu > LEO_PPP_MTU) mtu = LEO_PPP_MTU; }
			else if (t == 2 && l == 6) { accm = (uint32_t)o[2] << 24 | (uint32_t)o[3] << 16 | (uint32_t)o[4] << 8 | o[5]; ok = 1; }
			else if (t == 3 && l == 4 && o[2] == 0xc0 && o[3] == 0x23) { auth = 1; ok = 1; }
			else if (t == 3 && l == 5 && o[2] == 0xc2 && o[3] == 0x23 && o[4] == 5) { auth = 2; ok = 1; }
			else if (t == 5 && l == 6) ok = 1;
		} else if (t == 3 && l == 6 && !leo_ppp_zero(o + 2)) {
			for (i = 0; i < 4; i++) peer[i] = o[2 + i];
			ok = 1;
		}
		if (ok) continue;
		if (proto == 0xc021 && t == 3 && l >= 4 && p->naks < 5) continue;               /* another kind of login: below */
		for (i = 0; i < l; i++) w[r++] = o[i];
	}
	if (r > 4) { leo_ppp_control(p, proto, 4, d[1], w, r - 4); return; }
	if (proto == 0xc021)
		for (at = 4; at < n; at += d[at + 1])
			if (d[at] == 3 && !auth) { w[k++] = 3; w[k++] = 4; w[k++] = 0xc0; w[k++] = 0x23; }
	if (k > 4) { p->naks++; leo_ppp_control(p, proto, 3, d[1], w, k - 4); return; }
	for (i = 4; i < n; i++) w[i] = d[i];
	leo_ppp_control(p, proto, 2, d[1], w, n - 4);
	p->theirs = 1;
	if (proto == 0xc021) { p->mtu = mtu; p->accm = accm; p->auth = (uint8_t)auth; }
	else for (i = 0; i < 4; i++) p->peer[i] = peer[i];
}
/* The answer to our own Configure-Request. */
static void leo_ppp_told(struct leo_ppp *p, unsigned code, const uint8_t *d, uint32_t n, uint32_t now)
{
	uint32_t at, i;
	int wait = 0;
	if (d[1] != p->id) return;
	if (code == 2) { p->ours = 1; return; }
	for (at = 4; at + 2 <= n && d[at + 1] >= 2 && d[at + 1] <= n - at; at += d[at + 1]) {
		const uint8_t *o = d + at;
		const unsigned t = o[0], l = o[1];
		if (p->phase == LEO_PPP_LCP) {
			if (t == 2) p->no_accm = 1;
			if (t == 5) { if (code == 4) p->no_magic = 1; else p->magic = p->magic * 1103515245U + 12345U; }
			continue;
		}
		if (t == 3 && code == 4) { leo_ppp_end(p, LEO_PPP_E_ADDRESS); return; }
		if (code == 4) { if (t == 129) p->no_dns |= 1; if (t == 131) p->no_dns |= 2; continue; }
		if (l != 6) continue;
		if (t == 3) for (i = 0; i < 4; i++) p->ip[i] = o[2 + i];
		if (t == 129 || t == 131) {
			/* Qualcomm modems name 10.11.12.13 and .14 as long as the network has not told them the real ones: ask again a little later. */
			if (o[2] == 10 && o[3] == 11 && o[4] == 12) wait = 1;
			else for (i = 0; i < 4; i++) p->dns[t == 131][i] = o[2 + i];
		}
	}
	if (wait) { p->sent_at = now - LEO_PPP_AGAIN_MS + 1000; return; }
	if (p->tries < (p->phase == LEO_PPP_IPCP ? LEO_PPP_ADDRESS_TRIES : LEO_PPP_TRIES)) leo_ppp_request(p, now);
	else leo_ppp_end(p, p->phase == LEO_PPP_IPCP ? LEO_PPP_E_ADDRESS : LEO_PPP_E_OPTIONS);
}
static void leo_ppp_step(struct leo_ppp *p, uint32_t now)
{
	if (!p->ours || !p->theirs) return;
	if (p->phase == LEO_PPP_LCP) leo_ppp_phase(p, p->auth ? LEO_PPP_LOGIN : LEO_PPP_IPCP, now);
	else if (p->phase == LEO_PPP_IPCP) {
		if (leo_ppp_zero(p->ip)) leo_ppp_end(p, LEO_PPP_E_ADDRESS);
		else p->phase = LEO_PPP_UP;
	}
}
static void leo_ppp_frame(struct leo_ppp *p, uint32_t now)
{
	const uint8_t *d = p->rx;
	uint32_t n = p->rxn, len, i;
	unsigned proto;
	if (n < 6 || leo_ppp_fcs(0xffff, d, n) != 0xf0b8) { p->bad++; return; }
	n -= 2;
	if (d[0] == 0xff && d[1] == 3) { d += 2; n -= 2; }
	proto = d[0]; d++; n--;
	if (!(proto & 1)) { if (!n) return; proto = proto << 8 | d[0]; d++; n--; }
	p->frames++;
	if (proto == 0x21) {
		if (p->phase != LEO_PPP_UP || n < 20 || d[0] >> 4 != 4 || (d[0] & 15) < 5) return;
		len = (uint32_t)d[2] << 8 | d[3];
		if (len < (uint32_t)(d[0] & 15) * 4 || len > n) { p->bad++; return; }
		p->input(p->cookie, d, len);
		return;
	}
	if (n < 4 || (len = (uint32_t)d[2] << 8 | d[3]) < 4 || len > n) {
		if (proto == 0xc021 || proto == 0x8021 || proto == 0xc023 || proto == 0xc223) { p->bad++; return; }
		len = n;
	}
	if (proto == 0xc021) {
		const unsigned code = d[0];
		if (p->phase == LEO_PPP_DEAD) return;
		if (code == 5 || code == 6) {
			if (code == 5) leo_ppp_control(p, proto, 6, d[1], p->work, 0);
			leo_ppp_end(p, p->phase == LEO_PPP_TERM ? LEO_PPP_OK : p->phase == LEO_PPP_LOGIN ? LEO_PPP_E_LOGIN : LEO_PPP_E_PEER);
			p->phase = LEO_PPP_DEAD;
		} else if (p->phase == LEO_PPP_TERM) return;
		else if (code == 1) {
			if (p->phase != LEO_PPP_LCP) {          /* it begins anew: so do we */
				if (p->phase == LEO_PPP_UP) { leo_ppp_end(p, LEO_PPP_E_PEER); return; }
				p->no_dns = 0;
				p->phase = LEO_PPP_LCP;
				p->tries = p->naks = p->ours = p->theirs = 0;
				leo_ppp_asked(p, proto, d, len);        /* the answer first: with our request first, two impatient ends never agree */
				leo_ppp_request(p, now);
			} else leo_ppp_asked(p, proto, d, len);
		} else if (code >= 2 && code <= 4) { if (p->phase == LEO_PPP_LCP) leo_ppp_told(p, code, d, len, now); }
		else if (code == 9 && len >= 8) {
			for (i = 8; i < len; i++) p->work[i] = d[i];
			for (i = 0; i < 4; i++) p->work[4 + i] = p->no_magic ? 0 : (uint8_t)(p->magic >> (24 - 8 * i));
			leo_ppp_control(p, proto, 10, d[1], p->work, len - 4);
		} else if (code == 8 && len >= 6 && d[4] == 0x80 && d[5] == 0x21) leo_ppp_end(p, LEO_PPP_E_ADDRESS);
	} else if (proto == 0x8021) {
		if (p->phase == LEO_PPP_LOGIN) return;      /* it will ask again */
		if (p->phase != LEO_PPP_IPCP && p->phase != LEO_PPP_UP) return;
		if (d[0] == 5) { leo_ppp_control(p, proto, 6, d[1], p->work, 0); leo_ppp_end(p, LEO_PPP_E_PEER); return; }
		if (p->phase == LEO_PPP_UP && d[0] == 1) {  /* our answer was lost, or it wants other addresses */
			uint8_t was[4];
			for (i = 0; i < 4; i++) was[i] = p->peer[i];
			leo_ppp_asked(p, proto, d, len);
			for (i = 0; i < 4; i++) p->peer[i] = was[i];
			return;
		}
		if (p->phase != LEO_PPP_IPCP) return;
		if (d[0] == 1) leo_ppp_asked(p, proto, d, len);
		else if (d[0] <= 4) leo_ppp_told(p, d[0], d, len, now);
	} else if (proto == 0xc023) {
		if (p->phase != LEO_PPP_LOGIN || p->auth != 1 || d[1] != p->id) return;
		if (d[0] == 2) leo_ppp_phase(p, LEO_PPP_IPCP, now);
		else if (d[0] == 3) leo_ppp_end(p, LEO_PPP_E_LOGIN);
		return;
	} else if (proto == 0xc223) {
		if (p->phase != LEO_PPP_LOGIN || p->auth != 2) return;
		if (d[0] == 1 && len > 5 && d[4] && d[4] <= len - 5) {
			uint32_t at = 5 + 16;
			p->work[4] = 16;
			p->md5(p->work + 5, d[1], p->password, d + 5, d[4]);
			for (i = 0; p->user[i]; i++) p->work[at++] = (uint8_t)p->user[i];
			leo_ppp_control(p, proto, 2, d[1], p->work, at - 4);
			p->sent_at = now;
		} else if (d[0] == 3) leo_ppp_phase(p, LEO_PPP_IPCP, now);
		else if (d[0] == 4) leo_ppp_end(p, LEO_PPP_E_LOGIN);
		return;
	} else if (p->phase >= LEO_PPP_LOGIN && p->phase <= LEO_PPP_UP) {   /* CCP, IPv6 and others: Protocol-Reject */
		if (n > LEO_PPP_FRAME - 16) n = LEO_PPP_FRAME - 16;
		p->work[4] = (uint8_t)(proto >> 8); p->work[5] = (uint8_t)proto;
		for (i = 0; i < n; i++) p->work[6 + i] = d[i];
		leo_ppp_control(p, 0xc021, 8, ++p->id, p->work, n + 2);
		return;
	}
	leo_ppp_step(p, now);
}
static void leo_ppp_rx(struct leo_ppp *p, const uint8_t *b, uint32_t n, uint32_t now)
{
	while (n--) {
		uint8_t c = *b++;
		if (c == 0x7e) {
			if (p->rxn && !p->junk && !p->esc) leo_ppp_frame(p, now);
			else if (p->junk || p->esc) p->bad++;
			p->rxn = 0; p->esc = p->junk = 0;
		} else if (c == 0x7d) p->esc = 1;
		else {
			if (p->esc) { c ^= 32; p->esc = 0; }
			if (p->rxn < sizeof(p->rx)) p->rx[p->rxn++] = c; else p->junk = 1;
		}
	}
}
static void leo_ppp_tick(struct leo_ppp *p, uint32_t now)
{
	if (p->phase == LEO_PPP_DEAD || p->phase == LEO_PPP_UP || now - p->sent_at < LEO_PPP_AGAIN_MS) return;
	if (p->phase == LEO_PPP_TERM) {
		uint8_t w[4];
		if (p->terms++ >= LEO_PPP_TERM_TRIES) { p->phase = LEO_PPP_DEAD; return; }
		p->sent_at = now;
		leo_ppp_control(p, 0xc021, 5, ++p->id, w, 0);
		return;
	}
	if (p->tries >= (p->phase == LEO_PPP_IPCP ? LEO_PPP_ADDRESS_TRIES : LEO_PPP_TRIES)) {
		leo_ppp_end(p, p->phase == LEO_PPP_LCP ? LEO_PPP_E_SILENT : p->phase == LEO_PPP_LOGIN ? LEO_PPP_E_LOGIN : LEO_PPP_E_ADDRESS);
		return;
	}
	if (p->phase == LEO_PPP_LOGIN && p->auth == 2) { p->tries++; p->sent_at = now; return; } /* CHAP: the other side asks */
	/* Our request was taken: asking again would undo that on the other side. Only wait for its own request. */
	if (p->ours) { p->tries++; p->sent_at = now; return; }
	leo_ppp_request(p, now);
}
#endif
