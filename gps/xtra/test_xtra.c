/* PC test of src\xtra.c with invented files. test_xtra [ANSWER...]: also says whether real answers of a server (header and file) are taken. */
#include <stdio.h>
#include <string.h>
#include "xtra.h"
static int bad;
#define CHECK(x) do { if (!(x)) { printf("WRONG line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
static struct leo_xtra_state st;
static u32 now, up, kept_n, given_n, gives, fetches, stores, looks;
static unsigned char kept[200000], given[200000], net[200000];
static u32 net_n[8];                    /* per server: 0 = dead, else what the answer holds */
static int joined, give_bad, no_kernel;
static unsigned last_server;
static u32 file_time;
static void put(unsigned char *b, u32 v) { b[0] = (unsigned char)(v >> 24); b[1] = (unsigned char)(v >> 16); b[2] = (unsigned char)(v >> 8); b[3] = (unsigned char)v; }
static void make(unsigned char *b, u32 size, u32 t)
{
	u32 g = t - 315964800U, week = g / 604800U;
	memset(b, 7, size);
	b[0] = 1;
	put(b + 11, size);
	b[15] = (unsigned char)(week >> 8);
	b[16] = (unsigned char)week;
	put(b + 17, g % 604800U * 1000U);
}
static u32 answer(unsigned char *to, const char *head, u32 size, u32 t) { u32 n = (u32)strlen(head); memcpy(to, head, n); make(to + n, size, t); return n + size; }
static int o_state(struct leo_xtra_state *s) { *s = st; return no_kernel; }
static u32 o_clock(void) { return now; }
static u32 o_up(void) { return up; }
static int o_wifi(void) { return joined; }
static u32 o_load(unsigned char *b, u32 most) { u32 n = kept_n < most ? kept_n : most; ++looks; memcpy(b, kept, n); return n; }
static int o_store(const unsigned char *b, u32 n) { memcpy(kept, b, n); kept_n = n; ++stores; return 0; }
static u32 o_fetch(unsigned s, unsigned char *b, u32 most)
{
	(void)most;
	++fetches;
	last_server = s;
	CHECK(joined && st.wanted && now >= XTRA_CLOCK_MIN);
	return net_n[s] ? answer(b, "HTTP/1.1 200 OK\r\nServer: x\r\nContent-Length: 41013\r\nConnection: close\r\n\r\n", net_n[s], file_time) : 0;
}
static int o_give(const unsigned char *b, u32 n) { if (give_bad) return -1; memcpy(given, b, n); given_n = n; ++gives; return 0; }
static const struct xtra_ops op = { o_state, o_clock, o_up, o_wifi, o_load, o_store, o_fetch, o_give };
static struct xtra x;
static void begin(void)
{
	memset(&x, 0, sizeof x);
	memset(&st, 0, sizeof st);
	st.version = LEO_XTRA_VERSION;
	st.have = 1;
	now = 1798200000;
	file_time = now - 1200;
	up = 100;
	kept_n = given_n = gives = fetches = stores = looks = 0;
	joined = 1;
	give_bad = no_kernel = 0;
	for (int i = 0; i < 8; ++i) net_n[i] = 41013;
}
static int step(void) { int r = xtra_step(&x, &op, 4); now += 5; up += 5; return r; }
static int steps(int n) { int r = 0; while (n--) r |= step(); return r; }

int main(int c, char **v)
{
	u32 size = 0, n;
	begin(); no_kernel = 1; CHECK(step() == XTRA_END);
	begin(); st.have = 0; CHECK(step() == XTRA_END);
	begin(); CHECK(!steps(2000) && !fetches);                                       /* nobody uses GPS */
	begin(); st.wanted = 1; joined = 0; CHECK(!steps(2000) && !fetches);            /* no Wi-Fi */
	joined = 1; CHECK(step() == XTRA_GAVE_NEW && fetches == 1 && stores == 1 && given_n == 41013 && !memcmp(given, kept, 41013));
	CHECK(!steps(12 * 3600 / 5) && fetches == 1);                                   /* fresh */
	file_time = now + 13 * 3600; CHECK(steps(13 * 3600 / 5) == XTRA_GAVE_NEW && fetches == 2);     /* a day later, still in use */
	begin(); st.wanted = 1; now = 1000; CHECK(!steps(500) && !fetches && !looks);   /* clock not set yet */
	now = 1798200000; CHECK(step() == XTRA_GAVE_NEW);
	begin(); make(kept, kept_n = 41013, now - 3600); CHECK(step() == XTRA_GAVE_STORED && !fetches && gives == 1); st.wanted = 1; CHECK(!steps(100) && !fetches);       /* after a restart */
	begin(); make(kept, kept_n = 41013, now - 3 * 86400); st.wanted = 1; CHECK(step() == (XTRA_GAVE_STORED | XTRA_GAVE_NEW) && gives == 2);
	begin(); make(kept, kept_n = 41013, now - 8 * 86400); CHECK(!step() && !gives); /* too old */
	begin(); make(kept, kept_n = 41013, now + 5 * 86400); CHECK(!step() && !gives); /* from the future */
	begin(); make(kept, 41013, now); kept_n = 20000; CHECK(!step() && !gives);      /* cut off */
	begin(); st.wanted = 1; memset(net_n, 0, sizeof net_n); CHECK(step() == XTRA_FAILED); CHECK(steps(10) == XTRA_FAILED && fetches == 4);         /* all dead: a pause */
	steps(100); CHECK(fetches == 4); steps(24 * 720); printf("dead servers for a day: %u questions\n", fetches); CHECK(fetches < 120 && !gives && !stores);
	begin(); st.wanted = 1; net_n[0] = net_n[1] = 0; CHECK(steps(4) & XTRA_GAVE_NEW); CHECK(last_server == 2 && fetches == 3);
	begin(); st.wanted = 1; net_n[0] = 40000; CHECK(step() == XTRA_FAILED && !stores);        /* not as long as it says */
	begin(); st.wanted = 1; file_time = now - 9 * 86400; CHECK(steps(4) == XTRA_FAILED && !stores && !gives);      /* a server that stands still */
	begin(); st.wanted = 1; file_time = now - 40 * 3600; CHECK(step() == XTRA_GAVE_NEW); steps(720); CHECK(fetches == 1);          /* a bit old: not again and again */
	begin(); st.wanted = 1; give_bad = 1; CHECK(!step() && stores == 1); steps(100); CHECK(fetches == 1);
	n = answer(net, "HTTP/1.0 200 OK\r\n\r\n", 41013, now); CHECK(xtra_body(net, n, &size) == 19 && size == 41013 && leo_xtra_time(net + 19, size) == now);
	n = answer(net, "HTTP/1.1 404 Not Found\r\n\r\n", 41013, now); CHECK(!xtra_body(net, n, &size));
	n = answer(net, "HTTP/1.1 302 Found\r\nLocation: http://x/\r\n\r\n", 41013, now); CHECK(!xtra_body(net, n, &size));
	n = answer(net, "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", 41013, now); CHECK(!xtra_body(net, n, &size));
	n = answer(net, "HTTP/1.1 200 OK\r\ncontent-length: 41013\r\n\r\n", 41013, now); CHECK(xtra_body(net, n, &size) && !xtra_body(net, n - 1, &size));
	memset(net, 'a', sizeof net); memcpy(net, "HTTP/1.1 200 OK\r\n", 17); CHECK(!xtra_body(net, 100000, &size)); CHECK(!xtra_body(net, 5, &size));
	for (n = 0; n < 60; ++n) (void)xtra_body(net, n, &size);
	for (int i = 1; i < c; ++i) {
		FILE *f = fopen(v[i], "rb");
		n = f ? (u32)fread(net, 1, sizeof net, f) : 0;
		if (f) fclose(f);
		u32 at = xtra_body(net, n, &size), t = at ? leo_xtra_time(net + at, size) : 0;
		printf("real answer: %s, %u bytes, made at %u\n", t ? "taken" : "NOT taken", at ? size : 0, t);
		bad |= !t;
	}
	puts(bad ? "FAILED" : "ALL OK");
	return bad;
}
