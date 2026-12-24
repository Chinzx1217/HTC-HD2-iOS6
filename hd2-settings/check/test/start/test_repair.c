/* save.c and pictures.c: a start whose settings were not put back completely never writes a save. PHONE = test_save.c
 * with other names for main and the two functions below. With the source before the repair this must fail. */
#include PHONE
static int read_fails_from, read_fails_to, reads, no_room, order_wrong, saves, released;
#undef must
#define must(ok, text) do { if (!(ok)) { ++bad; printf("WRONG line %d %s\n", __LINE__, text); } } while (0)

int t_sysctl(const char *name, void *old, unsigned long *n, void *new, unsigned long m)
{
	u32 *in = new;
	int e = save_sysctl(name, old, n, new, m);
	if (in[0] == 1 && in[1] && ++reads >= read_fails_from && reads <= read_fails_to) *(int *)old = -5;
	if (in[0] == 2 && in[1]) ++saves;
	if (in[0] == 3) { released = 1; if (find(H) < 0 && find(L) < 0) order_wrong = 1; }
	return e;
}
int t_rename(const char *a, const char *b)
{
	if (no_room && !strcmp(b, N)) return -1;
	return save_rename(a, b);
}
void leo_location_keys(void) { }

static void reset(void) { read_fails_from = read_fails_to = reads = no_room = order_wrong = saves = released = 0; }
static int whole_card(void) { return !memcmp(card + 512, keep + 512, sizeof card - 512); }

int main(void)
{
	make_base();
	copy(&base, &fs, 0);
	yesterday();
	memcpy(keep, card, sizeof card);

	reset(); from(&base); start(0);                        /* a good start */
	must(is(N, "old note") && is(L, "chosen picture") && same_picture(H, 40) && released && !order_wrong, "good start: settings, chosen picture, the other one made");
	run(200); must(!saves, "nothing changed: nothing written");
	put(N, "next"); run(100); must(saves, "a change is saved");

	int tried = 0;                                         /* the card fails at each single read, then works again */
	for (int at = 1; at < 200; ++at) {
		memcpy(card, keep, sizeof card);
		reset(); read_fails_from = read_fails_to = at;
		from(&base); start(0);
		if (reads < at) break;
		++tried;
		must(released, "SpringBoard may start");
		int back = is(N, "old note");
		put(P, "defaults"); run(200); put(P, "defaults 2"); run(200); leo_save_tick(1);
		must(back || whole_card(), "one read fails: the saves on the card stay as they are");
		reset(); from(&base); start(0);
		must(back || is(N, "old note"), "and the next start has the settings");
	}
	must(tried == 3, "two headers and one sector of data");
	memcpy(card, keep, sizeof card);                       /* it never works again in this start */
	reset(); read_fails_from = 1; read_fails_to = 1 << 30; from(&base); start(0);
	put(P, "defaults"); run(200); put(P, "defaults 2"); run(200); leo_save_tick(1);
	must(whole_card(), "all reads fail: nothing written over the saves");

	memcpy(card, keep, sizeof card);                       /* one file cannot be put back */
	reset(); no_room = 1; from(&base); start(0);
	must(!is(N, "old note") && is(P, "old set"), "no room for one file: the others are back");
	put(P, "defaults"); run(200); put(P, "defaults 2"); run(200); leo_save_tick(1);
	must(whole_card(), "no room: the saves stay");

	memcpy(card, keep, sizeof card);                       /* starts that hang; the fourth is without settings */
	for (int i = 0; i < 3; ++i) { reset(); from(&base); start(0); run(10); }
	reset(); from(&base); start(0);
	must(!is(N, "old note"), "after three bad starts: without the settings");
	put(P, "defaults"); run(200); put(P, "defaults 2"); run(200); leo_save_tick(1);
	must(whole_card(), "but they are not written over");
	reset(); from(&base); start(0); must(is(N, "old note"), "and they are back after a start that worked");

	memcpy(card, keep, sizeof card);                       /* contents damaged: the other half; both damaged: from the beginning */
	u32 *a = (u32 *)(card + 512), *b = (u32 *)(card + 512 * (1 + (sizeof card / 512 - 1) / 2));
	u32 *newer = a[1] > b[1] ? a : b, *older = newer == a ? b : a;
	((unsigned char *)newer)[520] ^= 1;
	reset(); from(&base); start(0); must(is(N, "older note"), "damaged newer save: the older one, also without storage");
	unsigned char other[2048]; memcpy(other, older, sizeof other);
	put(N, "mine"); run(200);
	must(!memcmp(other, older, sizeof other), "the next save goes over the damaged one");
	reset(); from(&base); start(0); must(is(N, "mine"), "and is the newest");
	memcpy(card, keep, sizeof card);
	((unsigned char *)a)[520] ^= 1; ((unsigned char *)b)[520] ^= 1;
	reset(); from(&base); start(0); add("/private/var/mobile/Library/Notes", 040755); put(N, "new life"); run(200);
	reset(); from(&base); start(0); must(is(N, "new life"), "both damaged: saving goes on");

	memset(card, 0, sizeof card);                          /* one picture for both screens */
	reset(); from(&base); start(0); run(100); put(L, "both"); drop(find(H)); run(200); leo_save_tick(1);
	reset(); from(&base); start(0); run(700); must(is(L, "both") && find(H) < 0, "one picture for both screens: no home picture is made");
	put(L, "again");
	fresh(); memset(files, 0, sizeof files); leo_wallpaper_install(); must(find(L) >= 0, "the program alone again: a picture is there");

	printf("%d single read faults; %s\n", tried, bad ? "WRONG" : "ALL OK");
	return bad != 0;
}
