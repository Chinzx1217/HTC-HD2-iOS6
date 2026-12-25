/* Text messages: PDU <-> UTF-8 (3GPP 23.040 and 23.038). GSM 7-bit with the extension table, UCS-2 with surrogate pairs (emoji), long
 * messages in parts. For leo-phone, never in the kernel: what comes over the air is looked into only outside of it.
 * No library calls, no allocation; plain C, also C++. Own code. */
#ifndef LEO_SMS_H
#define LEO_SMS_H
#include "leo_call_abi.h"

enum { LEO_SMS_TEXT = 484 /* 160 characters of up to 3 bytes, and a 0 */, LEO_SMS_FROM = 40, LEO_SMS_JOINS = 6, LEO_SMS_MOST = 10 };
/* results of leo_sms_submit below 0 */
enum { LEO_SMS_E_NUMBER = -1, LEO_SMS_E_EMPTY = -2, LEO_SMS_E_LONG = -3, LEO_SMS_E_TEXT = -4 };

struct leo_sms_out { unsigned char bytes, pdu[LEO_SMS_PDU]; };
struct leo_sms_in {
	char from[LEO_SMS_FROM];                        /* number with + , or a name */
	unsigned short year; unsigned char month, day, hour, minute, second; short zone; /* minutes east of UTC; year 0 = no usable time */
	unsigned short ref; unsigned char part, parts;  /* parts 1 = a whole message */
	unsigned char data;                             /* 1 = not a text for people (binary, or for a program) */
	unsigned char silent;                           /* 1 = "type 0": not to be shown */
	char text[LEO_SMS_TEXT];
};

/* 23.038, default alphabet, as Unicode */
static const unsigned short leo_sms_gsm[128] = {
	'@', 0xa3, '$', 0xa5, 0xe8, 0xe9, 0xf9, 0xec, 0xf2, 0xc7, '\n', 0xd8, 0xf8, '\r', 0xc5, 0xe5,
	0x394, '_', 0x3a6, 0x393, 0x39b, 0x3a9, 0x3a0, 0x3a8, 0x3a3, 0x398, 0x39e, 0, 0xc6, 0xe6, 0xdf, 0xc9,
	' ', '!', '"', '#', 0xa4, '%', '&', '\'', '(', ')', '*', '+', ',', '-', '.', '/', '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', ':', ';', '<', '=', '>', '?',
	0xa1, 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', 0xc4, 0xd6, 0xd1, 0xdc, 0xa7,
	0xbf, 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p', 'q', 'r', 's', 't', 'u', 'v', 'w', 'x', 'y', 'z', 0xe4, 0xf6, 0xf1, 0xfc, 0xe0 };
static const struct { unsigned char code; unsigned short sign; } leo_sms_more[10] = {
	{ 0x0a, 0x0c }, { 0x14, '^' }, { 0x28, '{' }, { 0x29, '}' }, { 0x2f, '\\' }, { 0x3c, '[' }, { 0x3d, '~' }, { 0x3e, ']' }, { 0x40, '|' }, { 0x65, 0x20ac } };

/* -1 = not in the alphabet; 0x100 | code = behind an escape */
static inline int leo_sms_code(unsigned u)
{
	unsigned i;
	if (!u) return -1;
	for (i = 0; i < 128; i++) if (leo_sms_gsm[i] == u) return (int)i;
	for (i = 0; i < 10; i++) if (leo_sms_more[i].sign == u) return 0x100 | leo_sms_more[i].code;
	return -1;
}
/* One character; *t moves on. 0 = the end, 0xffffffff = not UTF-8 */
static inline unsigned leo_sms_utf8(const char **t)
{
	static const unsigned least[4] = { 0, 0x80, 0x800, 0x10000 };
	const unsigned char *p = (const unsigned char *)*t;
	unsigned n = *p < 0x80 ? 0 : *p >= 0xc2 && *p < 0xe0 ? 1 : (*p & 0xf0) == 0xe0 ? 2 : *p >= 0xf0 && *p < 0xf5 ? 3 : 9, u, i;
	if (n == 9) return 0xffffffffU;
	u = n ? *p & (0x3fU >> n) : *p;
	for (i = 1; i <= n; i++) { if ((p[i] & 0xc0) != 0x80) return 0xffffffffU; u = u << 6 | (p[i] & 0x3f); }
	if (u < least[n] || u > 0x10ffff || (u >= 0xd800 && u < 0xe000)) return 0xffffffffU;
	if (u) *t += n + 1;
	return u;
}
static inline unsigned leo_sms_put(char *out, unsigned at, unsigned cap, unsigned u)      /* returns the new end; leaves room for a 0 */
{
	unsigned n = u < 0x80 ? 1 : u < 0x800 ? 2 : u < 0x10000 ? 3 : 4, i;
	if (at + n >= cap) return at;
	if (n == 1) out[at] = (char)u;
	else {
		for (i = n - 1; i; i--) { out[at + i] = (char)(0x80 | (u & 0x3f)); u >>= 6; }
		out[at] = (char)((0xf00U >> n) | u);
	}
	return at + n;
}
static inline void leo_sms_septet(unsigned char *d, unsigned bit, unsigned v)             /* d is 0 there */
{
	d[bit >> 3] = (unsigned char)(d[bit >> 3] | v << (bit & 7));
	if ((bit & 7) > 1) d[(bit >> 3) + 1] = (unsigned char)(d[(bit >> 3) + 1] | v >> (8 - (bit & 7)));
}
static inline unsigned leo_sms_get7(const unsigned char *d, unsigned bit, unsigned bytes)
{
	unsigned v = (unsigned)d[bit >> 3] >> (bit & 7);
	if ((bit & 7) > 1 && (bit >> 3) + 1 < bytes) v |= (unsigned)d[(bit >> 3) + 1] << (8 - (bit & 7));
	return v & 0x7f;
}

/* How the text would go out: parts (below 0 = error); *ucs2, *left = characters free in the last part */
static inline int leo_sms_size(const char *text, int *ucs2, unsigned *left)
{
	const char *p;
	unsigned u, units, used = 0, total = 0, parts = 1, one, each, wide = 0;
	for (p = text; (u = leo_sms_utf8(&p)); ) { if (u == 0xffffffffU) return LEO_SMS_E_TEXT; if (leo_sms_code(u) < 0) wide = 1; }
	if (p == text) return LEO_SMS_E_EMPTY;
	one = wide ? 70 : 160;
	each = wide ? 67 : 153;
	for (p = text; (u = leo_sms_utf8(&p)); ) {
		units = wide ? (u > 0xffff ? 2 : 1) : (leo_sms_code(u) & 0x100 ? 2 : 1);
		if (used + units > each) { parts++; used = 0; }         /* a pair is never cut in two */
		used += units;
		total += units;
	}
	if (total <= one) { parts = 1; used = total; each = one; }
	if (ucs2) *ucs2 = (int)wide;
	if (left) *left = each - used;
	return parts > LEO_SMS_PARTS ? LEO_SMS_E_LONG : (int)parts;
}
/* The PDUs of a message. ref = a number that differs from message to message. Returns the parts, or LEO_SMS_E_... */
static inline int leo_sms_submit(const char *number, const char *text, unsigned ref, struct leo_sms_out out[LEO_SMS_PARTS])
{
	unsigned char head[16];
	unsigned h = 0, digits = 0, i, plus = number[0] == '+', u;
	const char *p = text;
	int wide = 0, parts, k;
	const char *n = number + plus;
	for (; n[digits]; digits++) if (digits >= 20 || !((n[digits] >= '0' && n[digits] <= '9') || n[digits] == '*' || n[digits] == '#')) return LEO_SMS_E_NUMBER;
	if (!digits) return LEO_SMS_E_NUMBER;
	parts = leo_sms_size(text, &wide, 0);
	if (parts < 0) return parts;
	head[h++] = (unsigned char)digits;
	head[h++] = plus ? 0x91 : 0x81;
	for (i = 0; i < digits; i += 2) {
		unsigned a = n[i] == '*' ? 10U : n[i] == '#' ? 11U : (unsigned)(n[i] - '0');
		unsigned b = i + 1 == digits ? 15U : n[i + 1] == '*' ? 10U : n[i + 1] == '#' ? 11U : (unsigned)(n[i + 1] - '0');
		head[h++] = (unsigned char)(a | b << 4);
	}
	for (k = 0; k < parts; k++) {
		unsigned char *d = out[k].pdu, *body;
		unsigned at = 0, used = 0, most = parts > 1 ? (wide ? 67U : 153U) : (wide ? 70U : 160U), udh = parts > 1 ? 6U : 0U;
		for (i = 0; i < LEO_SMS_PDU; i++) d[i] = 0;
		d[at++] = 0;                                            /* the service centre of the SIM */
		d[at++] = (unsigned char)(0x01 | (parts > 1 ? 0x40 : 0));  /* SUBMIT, no validity period */
		d[at++] = 0;                                            /* the modem gives it a number */
		for (i = 0; i < h; i++) d[at++] = head[i];
		d[at++] = 0;
		d[at++] = wide ? 0x08 : 0x00;
		body = d + at + 1;
		if (udh) { body[0] = 5; body[1] = 0; body[2] = 3; body[3] = (unsigned char)ref; body[4] = (unsigned char)parts; body[5] = (unsigned char)(k + 1); }
		for (;;) {
			const char *q = p;
			unsigned units;
			u = leo_sms_utf8(&q);
			if (!u) break;
			if (wide) {
				unsigned w = udh + 2 * used;
				units = u > 0xffff ? 2 : 1;
				if (used + units > most) break;
				if (units == 2) { unsigned x = u - 0x10000, a = 0xd800 | x >> 10; body[w] = (unsigned char)(a >> 8); body[w + 1] = (unsigned char)a; w += 2; u = 0xdc00 | (x & 0x3ff); }
				body[w] = (unsigned char)(u >> 8);
				body[w + 1] = (unsigned char)u;
			} else {
				int c = leo_sms_code(u);
				unsigned bit = (udh ? 49U : 0U) + 7 * used;
				units = c & 0x100 ? 2 : 1;
				if (used + units > most) break;
				if (units == 2) { leo_sms_septet(body, bit, 0x1b); bit += 7; }
				leo_sms_septet(body, bit, (unsigned)c & 0x7f);
			}
			used += units;
			p = q;
		}
		if (wide) { d[at] = (unsigned char)(udh + 2 * used); at += 1 + d[at]; }
		else { u = (udh ? 7U : 0U) + used; d[at] = (unsigned char)u; at += 1 + (7 * u + 7) / 8; }
		out[k].bytes = (unsigned char)at;
	}
	return parts;
}

static inline unsigned leo_sms_bcd(unsigned char b) { unsigned a = b & 15U, c = b >> 4; return a > 9 || c > 9 ? 255 : a * 10 + c; }
/* 1 = out holds a received message; 0 = something else (a report, one of our own) or damaged */
static inline int leo_sms_deliver(const unsigned char *b, unsigned n, struct leo_sms_in *out)
{
	static const char digit[] = "0123456789*#abc";
	unsigned at, first, len, i, k, dcs, udl, udh = 0, kind, size, bytes, t = 0;
	unsigned char *z = (unsigned char *)out;
	for (i = 0; i < sizeof(*out); i++) z[i] = 0;
	out->parts = out->part = 1;
	if (!n || b[0] > 12 || n < 2U + b[0]) return 0;
	at = 1U + b[0];
	first = b[at++];
	if ((first & 3) || at + 2 > n) return 0;
	len = b[at++];
	kind = b[at++];
	size = (len + 1) / 2;
	if (len > 20 || at + size + 10 > n) return 0;
	if ((kind & 0x70) == 0x50) {                                    /* a name, 7 bits */
		for (i = 0; i < len * 4 / 7; i++) { k = leo_sms_gsm[leo_sms_get7(b + at, 7 * i, size)]; t = leo_sms_put(out->from, t, LEO_SMS_FROM, k >= ' ' ? k : ' '); }
	} else {
		if ((kind & 0x70) == 0x10 && len) out->from[t++] = '+';
		for (i = 0; i < len; i++) { k = i & 1 ? b[at + i / 2] >> 4 : b[at + i / 2] & 15; if (k < 15) out->from[t++] = digit[k]; }
	}
	out->from[t] = 0;
	at += size;
	out->silent = b[at++] == 0x40;
	dcs = b[at++];
	{
		unsigned v[6], good = 1, zone = b[at + 6], quarters = leo_sms_bcd(zone & 0xf7);
		for (i = 0; i < 6; i++) if ((v[i] = leo_sms_bcd(b[at + i])) == 255) good = 0;
		if (good && v[1] >= 1 && v[1] <= 12 && v[2] >= 1 && v[2] <= 31 && v[3] < 24 && v[4] < 60 && v[5] < 60) {
			out->year = (unsigned short)(2000 + v[0]);
			out->month = (unsigned char)v[1]; out->day = (unsigned char)v[2]; out->hour = (unsigned char)v[3]; out->minute = (unsigned char)v[4]; out->second = (unsigned char)v[5];
			if (quarters <= 56) out->zone = (short)(zone & 8 ? -(int)quarters * 15 : (int)quarters * 15);
		}
	}
	at += 7;
	udl = b[at++];
	/* 0 = 7 bits, 1 = 8 bits, 2 = UCS-2 */
	kind = !(dcs & 0x80) ? (dcs & 0x20 ? 1 : dcs >> 2 & 3) : (dcs & 0xf0) == 0xf0 ? dcs >> 2 & 1 : (dcs & 0xf0) == 0xe0 ? 2 : (dcs & 0xf0) == 0xc0 || (dcs & 0xf0) == 0xd0 ? 0 : 1;
	if (kind == 3) kind = 0;
	bytes = kind ? udl : (7 * udl + 7) / 8;
	if (udl > (kind ? 140U : 160U) || at + bytes > n) return 0;
	b += at;
	if (first & 0x40) {                                             /* a header in front of the text */
		if (!bytes || (udh = 1U + b[0]) > bytes) return 0;
		for (i = 1; i + 2 <= udh; i += 2U + b[i + 1]) {
			const unsigned char *v = b + i + 2;
			unsigned l = b[i + 1];
			if (i + 2 + l > udh) return 0;
			if ((b[i] == 0 && l == 3) || (b[i] == 8 && l == 4)) {
				if (l == 3) out->ref = v[0]; else out->ref = (unsigned short)(v[0] << 8 | v[1]);
				if (v[l - 2] && v[l - 1] && v[l - 1] <= v[l - 2]) { out->parts = v[l - 2]; out->part = v[l - 1]; }
			} else if (b[i] == 4 || b[i] == 5) out->data = 1;       /* for a port, that is for a program */
		}
	}
	if (kind == 1 || out->data) { out->data = 1; return 1; }
	t = 0;
	if (!kind) {
		int escape = 0;
		for (i = (udh * 8 + 6) / 7; i < udl; i++) {
			unsigned c = leo_sms_get7(b, 7 * i, bytes), u = leo_sms_gsm[c];
			if (escape) {
				for (k = 0; k < 10; k++) if (leo_sms_more[k].code == c) u = leo_sms_more[k].sign;
				escape = 0;
			} else if (c == 0x1b) { escape = 1; continue; }
			t = leo_sms_put(out->text, t, LEO_SMS_TEXT, u == '\r' || u == 0x0c ? '\n' : u ? u : ' ');
		}
	} else for (i = udh; i + 1 < bytes; i += 2) {
		unsigned u = (unsigned)b[i] << 8 | b[i + 1];
		if (u >= 0xd800 && u < 0xdc00 && i + 3 < bytes && (b[i + 2] & 0xfc) == 0xdc) {
			u = 0x10000 + ((u & 0x3ff) << 10) + ((unsigned)(b[i + 2] & 3) << 8 | b[i + 3]);
			i += 2;
		} else if (u >= 0xd800 && u < 0xe000) u = 0xfffd;
		t = leo_sms_put(out->text, t, LEO_SMS_TEXT, u == '\r' || u == 0x0c ? '\n' : u < ' ' && u != '\n' ? ' ' : u);
	}
	out->text[t] = 0;
	return 1;
}

/* ---- long messages: parts arrive in any order, twice, or never ---- */
struct leo_sms_join { struct { unsigned have, since; unsigned short index[LEO_SMS_MOST]; struct leo_sms_in head; char text[LEO_SMS_MOST][LEO_SMS_TEXT]; } slot[LEO_SMS_JOINS]; };
static inline int leo_sms_same(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
/* The place it was put in; *whole = all parts are there. -1 = not one part of several, or too many parts: show it alone. When all places
 * are taken by others the oldest one is lost here (it is still on the SIM). now = seconds, never 0. */
static inline int leo_sms_add(struct leo_sms_join *j, const struct leo_sms_in *m, unsigned index, unsigned now, int *whole)
{
	int s, best = 0;
	unsigned i;
	*whole = 0;
	if (m->parts < 2 || m->parts > LEO_SMS_MOST) return -1;
	for (s = 0; s < LEO_SMS_JOINS; s++)
		if (j->slot[s].have && j->slot[s].head.ref == m->ref && j->slot[s].head.parts == m->parts && leo_sms_same(j->slot[s].head.from, m->from)) break;
	if (s == LEO_SMS_JOINS) {
		for (s = 1; s < LEO_SMS_JOINS; s++) if (j->slot[best].have && (!j->slot[s].have || j->slot[s].since < j->slot[best].since)) best = s;
		s = best;
		j->slot[s].have = 0;
		j->slot[s].since = now;
		j->slot[s].head = *m;
	}
	if (!(j->slot[s].have & 1U << m->part)) {
		for (i = 0; i < LEO_SMS_TEXT; i++) j->slot[s].text[m->part - 1][i] = m->text[i];
		j->slot[s].index[m->part - 1] = (unsigned short)index;
		j->slot[s].have |= 1U << m->part;
		if (m->part == 1) { unsigned since = j->slot[s].since; j->slot[s].head = *m; j->slot[s].since = since; }  /* the time of the first part */
	}
	*whole = j->slot[s].have == (2U << m->parts) - 2;
	return s;
}
/* The text of a place; a missing part shows as "…". Returns its bytes; frees the place with done. */
static inline unsigned leo_sms_joined(struct leo_sms_join *j, int s, char *out, unsigned cap, int done)
{
	unsigned at = 0, p, i;
	for (p = 0; p < j->slot[s].head.parts; p++) {
		if (!(j->slot[s].have & 2U << p)) { at = leo_sms_put(out, at, cap, 0x2026); continue; }
		for (i = 0; j->slot[s].text[p][i] && at + 1 < cap; i++) out[at++] = j->slot[s].text[p][i];
	}
	if (at + 1 >= cap && at && (out[at - 1] & 0x80)) {                       /* cut: not in the middle of a character */
		while (at && (out[at - 1] & 0xc0) == 0x80) at--;
		if (at) at--;
	}
	out[at] = 0;
	if (done) j->slot[s].have = 0;
	return at;
}
#endif
