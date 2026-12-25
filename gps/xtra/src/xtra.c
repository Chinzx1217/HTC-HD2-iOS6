#include "xtra.h"
static unsigned char bytes[XTRA_ANSWER_MAX];

static int same(const unsigned char *a, const char *low)        /* low: small letters; 1 = a begins so, in any case */
{
	for (; *low; ++a, ++low) if ((*a >= 'A' && *a <= 'Z' ? *a + 32 : *a) != *low) return 0;
	return 1;
}
u32 xtra_body(const unsigned char *b, u32 n, u32 *size)
{
	u32 at, length = 0, told = 0;
	if (n < 32 || !same(b, "http/1.") || !same(b + 8, " 200")) return 0;
	for (at = 0; ; ++at) {
		if (at + 32 > n || at > 4000) return 0;
		if (b[at] != '\r' || b[at + 1] != '\n') continue;
		if (b[at + 2] == '\r' && b[at + 3] == '\n') break;
		if (same(b + at + 2, "transfer-encoding:") || same(b + at + 2, "content-encoding:")) return 0;
		if (same(b + at + 2, "content-length:")) {
			u32 i = at + 17;
			while (i < n && b[i] == ' ') ++i;
			for (length = 0; i < n && b[i] >= '0' && b[i] <= '9' && length <= LEO_XTRA_MAX; ++i) length = length * 10 + (u32)(b[i] - '0');
			told = 1;
		}
	}
	at += 4;
	if (told && length != n - at) return 0;                         /* cut off, or more than it said */
	*size = n - at;
	return at;
}

int xtra_step(struct xtra *x, const struct xtra_ops *op, unsigned servers)
{
	struct leo_xtra_state s;
	u32 now, n, at, size, made;
	int did = 0;
	if (op->state(&s) || s.version != LEO_XTRA_VERSION || !s.have) return XTRA_END;
	now = op->clock();
	if (now < XTRA_CLOCK_MIN) return 0;                             /* the kernel would not give it either, and the age is not known */
	if (!x->loaded) {
		x->loaded = 1;
		n = op->load(bytes, sizeof bytes);
		made = n ? leo_xtra_time(bytes, n) : 0;
		if (made && made < now + XTRA_AWAY && now < made + XTRA_USABLE) {
			x->made = made;
			if (!op->give(bytes, n)) did |= XTRA_GAVE_STORED;
		}
	}
	if (!s.wanted || (x->made && now < x->made + XTRA_FRESH) || op->uptime() < x->next || !op->wifi()) return did;
	n = op->fetch(x->server % servers, bytes, sizeof bytes);
	at = n && n < sizeof bytes ? xtra_body(bytes, n, &size) : 0;
	made = at ? leo_xtra_time(bytes + at, size) : 0;
	if (!made || made + XTRA_AWAY < now || made > now + XTRA_AWAY) {
		++x->server;
		if (++x->failed % servers) x->next = op->uptime() + 5;  /* the next server soon, a pause after all of them */
		else x->next = op->uptime() + (x->failed / servers < XTRA_MANY ? XTRA_AFTER_BAD : XTRA_AFTER_MANY);
		return did | XTRA_FAILED;
	}
	x->failed = 0;
	x->made = made;
	x->next = op->uptime() + XTRA_AFTER_GOOD;                       /* also when the server's file is a day old */
	(void)op->store(bytes + at, size);
	if (!op->give(bytes + at, size)) did |= XTRA_GAVE_NEW;
	return did;
}
