/* "leo-wifi-dhcp early": the settings are put back before launchd starts any job.
 *
 * As a job this program works against some fifteen others that start in the same moment: on the phone the settings were back 42 to 76 s
 * after its start (phone-gl-7 to 9). SpringBoard waits 8 s for them, locationd not at all. /bin/launchctl of iOS 6.1.6 reads
 * /etc/launchd.conf after its file checks and before it loads the jobs, and waits for each line of it. One line there,
 *     bsexec .. /usr/local/libexec/leo-early          (guard.c: starts "leo-wifi-dhcp early", waits a limited time)
 * does the same work alone, and everything that starts afterwards finds its files. Without that line all is as before.
 *
 * It makes the pictures and puts the files back with the same functions as the daemon, says so to the kernel and ends. It writes nothing to
 * HD2SAVE.BIN. The daemon counts the start and sets the switches as ever; what it has to know comes through a shared memory object: that is
 * in the kernel's memory, so none of an earlier start can be found. No object, or a wrong one: the daemon does everything itself as before.
 * That is so when the early run was cut off, when it had to leave one single file out, and without a save file.
 * After LIMIT seconds the kernel ends it: a card that does not answer cannot stop the start. */
#include "runtime_abi.h"
#include "leo_early.h"
enum { LIMIT = 20, MAGIC = 0x31444e48, PAGE = 4096, READ_WRITE = 2, CREATE = 0x200, NEW = 0x800, SHARED = 1 };
#define NAME "leo.start"
extern int shm_open(const char *, int, ...), shm_unlink(const char *), ftruncate(int, leo_i64), close(int), munmap(void *, leo_size);
extern void *mmap(void *, leo_size, int, int, int, leo_i64);
extern unsigned alarm(unsigned);
extern unsigned long crc32(unsigned long, const unsigned char *, unsigned);
extern void leo_wallpaper_install(void);
int leo_early_on;

static leo_u32 sum(const struct leo_hand *h) { return (leo_u32)crc32(0, (const unsigned char *)&h->kept, (unsigned)(sizeof *h - 2 * sizeof h->magic)); }

/* put: *h goes in, only into a new object. Else: what is there comes out. 0 = done */
static int object(struct leo_hand *h, int put)
{
	int f = shm_open(NAME, put ? READ_WRITE | CREATE | NEW : READ_WRITE, 0600), bad = 1;
	if (f < 0) return 1;
	void *at = put && ftruncate(f, PAGE) ? (void *)-1L : mmap(0, PAGE, 3, SHARED, f, 0);
	if (at != (void *)-1L) {
		if (put) (void)memcpy(at, h, sizeof *h); else (void)memcpy(h, at, sizeof *h);
		(void)munmap(at, PAGE);
		bad = 0;
	}
	(void)close(f);
	return bad;
}

int leo_early_take(struct leo_hand *h)
{
	if (leo_early_on || object(h, 0)) return 0;
	(void)shm_unlink(NAME);                         /* once: started again this program does as it always did */
	return h->magic == MAGIC && h->check == sum(h);
}

void leo_early_give(struct leo_hand *h)
{
	if (!leo_save_give(h)) { leo_time("NOT everything is back, the daemon does it again", "", 0); return; }
	h->magic = MAGIC;
	h->check = sum(h);
	if (object(h, 1)) { leo_time("no shared memory, the daemon does it again", "", 0); return; }
	(void)alarm(0);
	(void)leo_save_release();
}

/* 1 = this was the early run */
int leo_early(int argc, char **argv)
{
	static const char word[] = "early";
	if (argc != 2) return 0;
	for (unsigned i = 0; i < sizeof word; ++i) if (argv[1][i] != word[i]) return 0;
	leo_early_on = 1;
	if (leo_save_board()) return 1;                 /* by hand on a running phone: the old files would go over the new ones */
	(void)alarm(LIMIT);
	leo_time("begins", "", 0);
	leo_wallpaper_install();
	leo_time("ends", "", 0);
	return 1;
}
