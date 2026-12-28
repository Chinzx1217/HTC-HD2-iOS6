/* PC test: Faster Picture is asked for again when it is wished and does not run. switches.c with made-up kernel, card and file. */
extern int printf(const char *, ...), puts(const char *), strcmp(const char *, const char *);
#define LEO_SWITCHES_TEST
#include "switches.c"
static struct leo_hd2_state k;
static struct leo_clean_record card;
static int refuse, sets, fails, known, lines;
static struct asked file;
static int changed;
#define OK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); ++fails; } } while (0)
static int read_file(struct asked *out) { if (!changed) return 0; changed = 0; for (int i = 1; i < ASKS; ++i) out->key[i] = file.key[i]; return 1; }
void syslog(int p, const char *f, ...) { (void)p; (void)f; ++lines; }
int leo_save_clean(struct leo_clean_record *r) { *r = card; return known; }
int leo_save_set_clean(const struct leo_clean_record *r) { card = *r; known = 1; return 0; }
int leo_save_count_start(const struct leo_clean_record *r) { return leo_save_set_clean(r); }
leo_u32 notify_register_check(const char *n, int *t) { (void)n; *t = 0; return 1; }
leo_u32 notify_check(int t, int *p) { (void)t; *p = 0; return 0; }
leo_u32 notify_get_state(int t, leo_u64 *s) { (void)t; *s = 0; return 0; }
int sysctlbyname(const char *n, void *out, leo_size *size, void *in, leo_size m)
{
	(void)m;
	if (strcmp(n, "kern.leohd2")) return -1;
	if (in) {
		const struct leo_hd2_set *s = in;
		if (s->key == LEO_HD2_NOTE) k.note = s->value;
		else if (s->key == LEO_HD2_PICTURE) {
			++sets;
			if (refuse) return -1;
			k.on = (k.on & ~128u) | s->value << 7;
			if (k.spare[1]) k.spare[1] = 0x100 | s->value * 2;
		} else k.on = (k.on & ~(1u << s->key)) | s->value << s->key;
	}
	if (out) { memcpy(out, &k, sizeof k); *size = sizeof k; }
	return 0;
}
static void phone(unsigned have) { memset(&k, 0, sizeof k); k.version = 1; k.have = have; k.spare[1] = 0; sets = 0; changed = 1; leo_switches_boot(); }        /* the first look finds the file as it is */
static void secs(int n) { while (n--) leo_switches_tick(0); }
int main(void)
{
	/* the owner switches it on; that is remembered */
	phone(0xbe); OK(k.note == LEO_NOTE_STARTED && !sets); secs(3);
	file.key[LEO_T_PICTURE] = 1 << 4 | 1; changed = 1; secs(1); OK(sets == 1 && k.on >> 7 & 1); secs(300); OK(sets == 1);
	/* the display was not ready when the daemon started: before, nobody asked again */
	phone(0x3e); OK(!sets); secs(100); OK(!sets); k.have = 0xbe; secs(59); OK(!sets); secs(1); OK(sets == 1 && k.on >> 7 & 1); secs(200); OK(sets == 1);
	/* the display fell back to the ordinary way */
	k.on &= ~128u; secs(59); OK(sets == 1); secs(1); OK(sets == 2 && k.on >> 7 & 1);
	/* the same with the field of B25, where the bit in on is only the wish */
	k.spare[1] = 0x102; k.on |= 128; secs(100); OK(sets == 2); k.spare[1] = 0x100; secs(61); OK(sets == 3 && k.spare[1] == 0x102);
	/* paused by Maximum Smoothness: hands off */
	k.spare[1] = 0x100; k.spare[0] = 128; secs(300); OK(sets == 3); k.spare[0] = 0; k.spare[1] = 0x102; secs(1);
	/* refused: once a minute, not many lines */
	refuse = 1; k.spare[1] = 0x100; lines = 0; secs(1200); OK(sets == 23 && lines <= 10); refuse = 0;
	/* off by hand stays off */
	file.key[LEO_T_PICTURE] = 2 << 4 | 0; changed = 1; secs(1); int n = sets; secs(500); OK(sets == n && !(k.spare[1] & 3));
	phone(0xbe); secs(500); OK(!sets);
	/* without the GPU nothing is asked for */
	file.key[LEO_T_PICTURE] = 3 << 4 | 1; changed = 1; secs(1); n = sets; k.on &= ~128u; k.note = LEO_NOTE_FORCED; secs(300); OK(sets == n);
	puts(fails ? "FAILED" : "PASSED");
	return fails != 0;
}
