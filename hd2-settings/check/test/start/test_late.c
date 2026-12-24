/* SpringBoard first, settings 60 s later. PHONE = test_save.c with other names for main, t_sysctl, t_notify and t_rename. */
#include PHONE
static u32 now_ms;
static int slow, told, order_bad, board_made, told_before, first_wrong, first_seen;
static int home_should = 40;
#undef must
#define must(ok, text) do { if (!(ok)) { ++bad; printf("WRONG line %d %s\n", __LINE__, text); } } while (0)
u32 leo_ms(void) { return now_ms += 3; }
void leo_location_keys(void) { }

/* SpringBoard without a lock screen file: the default picture for the lock screen, no home screen file */
static void board_default(void)
{
	static unsigned char b[320 * 480 * 4 + 24];
	u32 t[6] = { 0, 320, 480, 0, 1, 0xcba43291 };
	if (find(SB) < 0) add(SB, 040755);
	if (find(L) >= 0) return;
	for (int i = 0; i < 320 * 480 * 4; ++i) b[i] = i % 4 == 3 ? 255 : 90;
	memcpy(b + 320 * 480 * 4, t, 24);
	int i = add(L, 0100644);
	fs.n[i].data = malloc(sizeof b + 1); memcpy(fs.n[i].data, b, sizeof b); fs.n[i].size = sizeof b; fs.n[i].synced = 1;
	board_made = 1;
}
int t_sysctl(const char *name, void *old, unsigned long *n, void *new, unsigned long m)
{
	u32 *in = new;
	if (slow && in[0] == 1 && in[1] > 1) {                  /* the first sector of data: SpringBoard starts, waits, goes on */
		if (!springboards) springboards = 1;
		else if (slow == 2) {                           /* it goes on after 8 s and shows what is there */
			now_ms += 60000;
			if (find(L) < 0) board_default();
			first_seen = 1;
			if (!same_picture(H, home_should) || !same_picture(L, 90)) first_wrong = 1;
		}
		else now_ms += 2000;
		if (slow == 1) slow = 0;
	}
	return save_sysctl(name, old, n, new, m);
}
u32 t_notify(const char *s)
{
	if (!strcmp(s, "com.apple.springboard.wallpaperchanged")) {
		++told;
		if (springboards && find(L) < 0) order_bad = 1;
	}
	return save_notify(s);
}
int t_rename(const char *a, const char *b) { return save_rename(a, b); }

static void begin(int kind)
{
	from(&base); fresh(); memset(files, 0, sizeof files);
	ops = cut_at = told = order_bad = board_made = first_wrong = first_seen = 0; springboards = 0; slow = kind;
	leo_wallpaper_install();
	slow = 0; springboards = 1; told_before = told;
}

int main(void)
{
	make_base();
	copy(&base, &fs, 0);

	/* 1. nothing chosen, as on the phone: some settings, no pictures in the save */
	begin(0); must(!told, "a first start: nothing to tell");
	run(100); add("/private/var/mobile/Library/Notes", 040755); put(N, "old note"); run(200); leo_save_tick(1);
	memcpy(keep, card, sizeof card);
	begin(0); must(!told && same_picture(H, 40) && same_picture(L, 90) && is(N, "old note"), "in time: nobody is told");
	run(300); must(!told, "in time: also not later");
	begin(1); must(!told, "SpringBoard waited 2 s: nobody is told"); run(300); must(!told, "and not later");

	begin(2);
	must(first_seen && !first_wrong && !board_made, "late: SpringBoard sees the right pictures at its first look");
	must(told == 1 && !order_bad, "late: SpringBoard is told once, with the files in place");
	must(same_picture(H, 40) && same_picture(L, 90) && is(N, "old note"), "late: both pictures and the settings are there");
	run(29); must(told == 1, "not yet again"); run(1); must(told == 2, "again after 30 s"); run(400); must(told == 2, "then never again");
	leo_save_tick(1);
	begin(0); must(is(N, "old note") && same_picture(H, 40) && same_picture(L, 90), "the next start is right");

	/* 2. SpringBoard's own picture was not saved: a save without it stays small */
	memcpy(card, keep, sizeof card);
	begin(2); put(N, "note 2"); run(300); leo_save_tick(1);
	{ u32 *a = (u32 *)(card + 512), *b = (u32 *)(card + 512 * (1 + (sizeof card / 512 - 1) / 2)); u32 *h = a[1] > b[1] ? a : b;
	  must(h[3] < 100000, "late: SpringBoard's lock picture is not in the save"); }

	/* 3. an older daemon has saved it: it is recognised and falls out, the home picture is right */
	memcpy(card, keep, sizeof card);
	begin(0); put(L, "x"); drop(find(L)); board_default(); run(300); leo_save_tick(1);
	{ u32 *a = (u32 *)(card + 512), *b = (u32 *)(card + 512 * (1 + (sizeof card / 512 - 1) / 2)); u32 *h = a[1] > b[1] ? a : b;
	  must(h[3] > 600000, "(such a save is there)"); }
	for (int k = 0; k < 2; ++k) { begin(k * 2); must(same_picture(L, 90) && same_picture(H, 40) && !first_wrong && first_seen == k, "old save with SpringBoard's picture: both pictures right, also at the first look"); }
	put(N, "note 3"); run(300); leo_save_tick(1);
	{ u32 *a = (u32 *)(card + 512), *b = (u32 *)(card + 512 * (1 + (sizeof card / 512 - 1) / 2)); u32 *h = a[1] > b[1] ? a : b;
	  must(h[3] < 100000, "it falls out of the save"); }

	/* 4. the user chooses the home picture by hand after such a late start, then the lock picture */
	memcpy(card, keep, sizeof card);
	begin(2); run(5); put(H, "home by hand"); run(300); leo_save_tick(1); must(is(H, "home by hand"), "the choice is not touched");
	begin(0); must(is(H, "home by hand") && same_picture(L, 90), "home by hand: kept");
	begin(2); must(is(H, "home by hand") && told == 1 && !first_wrong, "home by hand: kept in a late start, and told; the default ones before"); run(700); must(is(H, "home by hand"), "and stays");
	put(L, "lock by hand"); run(300); leo_save_tick(1);
	begin(2); must(is(H, "home by hand") && is(L, "lock by hand"), "both by hand, late start"); run(700); leo_save_tick(1);
	begin(0); must(is(H, "home by hand") && is(L, "lock by hand"), "both by hand, next start");

	/* 5. one picture for both screens, once a photo and once the default picture itself */
	memcpy(card, keep, sizeof card);
	begin(0); run(50); put(L, "both"); drop(find(H)); run(700); leo_save_tick(1);
	for (int k = 0; k < 2; ++k) { begin(2 * k); run(700); must(is(L, "both") && find(H) < 0, "one picture for both: no home picture"); leo_save_tick(1); }
	memcpy(card, keep, sizeof card);
	begin(0); run(650); drop(find(L)); board_default(); drop(find(H)); run(300); leo_save_tick(1);
	for (int k = 0; k < 3; ++k) { begin(2 * (k & 1)); run(700); must(same_picture(L, 90) && find(H) < 0, "the default picture for both by hand: kept"); leo_save_tick(1); }
	/* 6. SpringBoard even before this program */
	memcpy(card, keep, sizeof card);
	from(&base); fresh(); memset(files, 0, sizeof files); ops = cut_at = told = order_bad = 0; slow = 0; springboards = 1; board_default();
	leo_wallpaper_install();
	must(told == 1 && !order_bad && same_picture(H, 40) && same_picture(L, 90) && is(N, "old note"), "SpringBoard before the program: both pictures made, told");
	run(300); leo_save_tick(1);
	begin(0); must(same_picture(H, 40) && same_picture(L, 90) && !told, "and the next start is right");
	/* 7. a picture chosen by hand that comes back within the second in which the other was made is still a choice */
	put(L, "lock by hand"); run(300); leo_save_tick(1);
	for (int k = 0; k < 3; ++k) { begin(0); put(N, k & 1 ? "a" : "b"); run(300); leo_save_tick(1); }
	begin(0); must(is(L, "lock by hand") && same_picture(H, 40), "lock by hand: kept over many starts");
	printf("%s\n", bad ? "WRONG" : "ALL OK");
	return bad != 0;
}
