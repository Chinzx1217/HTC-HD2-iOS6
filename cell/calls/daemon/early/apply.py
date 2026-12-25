"""apply.py DAEMON-SRC   puts the early run and the time marks into a copy of the common daemon's source (daemon\\make.py). Every place must be there exactly once."""
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
T = '\t'
EDITS = {
    'entry.c': [
        ('extern int main(void);', 'extern int main(int, char **); /* LC_MAIN: dyld gives both */'),
        ('void leo_dhcp_start(void){exit(main());}', 'void leo_dhcp_start(int argc,char **argv){exit(main(argc,argv));}'),
    ],
    'daemon.c': [
        ('int main(void) {', 'extern int leo_early(int,char **); /* early.c */\nextern void leo_time(const char *,const char *,leo_u32); /* save.c */\n'
                            'int main(int argc,char **argv) {\n if(leo_early(argc,argv))return 0;'),
        (' leo_switches_boot();', ' leo_time("begins","",0);\n leo_switches_boot();\n leo_time("switches are on","",0);'),
        (' leo_brightness_again();\n', ' leo_brightness_again();\n leo_time("brightness is set","",0);\n'),
    ],
    'gps.c': [
        ('#include "leo_gps.h"\n', '#include "leo_gps.h"\n#include "leo_early.h"\n'),
        ('extern int rename(const char *, const char *), unlink(const char *);\n',
         'extern int rename(const char *, const char *), unlink(const char *);\n'
         'extern int shm_open(const char *, int, ...), close(int), fflush(LeoFILE *), fileno(LeoFILE *), fsync(int);\n'),
        # with permanent storage a cut right after the rename must not leave an empty file: the permissions beside the switch would be gone
        ('\t\tbad |= fclose(f) != 0;\n', '\t\tbad |= fflush(f) || fsync(fileno(f));\n\t\tbad |= fclose(f) != 0;\n'),
        ('void leo_location_keys(void)\n{\n', '''/* Location Services goes off once in each start of the phone. launchd starts this program again when it ends: by then the switch is the
 * owner's. The mark is a name in the kernel's memory, gone when the phone goes off. The early run does not set it: when the daemon has to do
 * its work again, the old file is back and the switch has to go off again. */
#define OFF_DONE "leo.location"
void leo_location_done(void)
{
	int f = shm_open(OFF_DONE, 0x202, 0600);        /* O_CREAT | O_RDWR */
	if (f >= 0) (void)close(f);
}
static int off_done(void)
{
	int f = leo_early_on ? -1 : shm_open(OFF_DONE, 2, 0600);
	if (f < 0) return 0;
	(void)close(f);
	return 1;
}
void leo_location_keys(void)
{
'''),
        ('\tchange(LOCATION, LOCATION ".leo", off, sizeof off - 1, enabled, 1, 0);\n\tchange(LOCATION2, LOCATION2 ".leo", off, sizeof off - 1, enabled, 1, 0);\n',
         '''	if (!off_done()) {
		change(LOCATION, LOCATION ".leo", off, sizeof off - 1, enabled, 1, 0);
		change(LOCATION2, LOCATION2 ".leo", off, sizeof off - 1, enabled, 1, 0);
		if (!leo_early_on) leo_location_done();
		leo_time("Location Services is off", "", 0);
	}
'''),
    ],
    'pictures.c': [
        ('#include "runtime_abi.h"\n', '#include "runtime_abi.h"\n#include "leo_early.h"\n'),
        ('\tint lock = 20, home = 20, late = ', '''\tstruct leo_hand hand;
	if (leo_early_take(&hand)) {                    /* all of this was done before the jobs were started */
		kept = (int)hand.kept;
		lock_sum = hand.lock_sum;
		leo_save_take(&hand);
		(void)leo_save_release();
		return;
	}
	(void)memset(&hand, 0, sizeof hand);
	int lock = 20, home = 20, late = '''),
        ('\tif (!kept) leo_save_wallpapers((!lock) | (!home) << 1);\n', '\tif (!kept) leo_save_wallpapers((!lock) | (!home) << 1);\n\tleo_time("pictures are made", "", 0);\n'),
        ('\tint behind = leo_save_release(), own = 0;\n\tif (behind || (late && !kept)) {', '\tint behind = leo_early_on ? 0 : leo_save_release(), own = 0;\n\tif (!leo_early_on && (behind || (late && !kept))) {'),
        ('\tfree(small);\n\tLeoFILE *console = fopen("/dev/console", "w");\n', '''	free(small);
	if (leo_early_on) {                             /* the kernel hears of it last: then nothing has to wait */
		hand.kept = (leo_u32)kept;
		hand.lock_sum = lock_sum;
		leo_early_give(&hand);
	}
	LeoFILE *console = fopen("/dev/console", "w");
'''),
    ],
    'save.c': [
        ('#include "leo_clean.h"\n', '#include "leo_clean.h"\n#include "leo_early.h"\n'),
        ('static void one(Walk *w, const char *path, const Stat *s)\n', '''/* one line for the log: ms since the phone began, who, what */
void leo_time(const char *what, const char *more, leo_u32 number)
{
	static char text[PATH + 128];
	if (length(what) + length(more) > PATH) return;
	(void)memcpy(text, "leo-time: ", 10);
	leo_u32 n = 10, d = 1000000000, v = leo_ms();
	for (int k = 0; k < 2; ++k) {
		while (d > 1 && v / d == 0) d /= 10;
		for (; d; d /= 10) text[n++] = (char)('0' + v / d % 10);
		if (k) break;
		const char *parts[3] = { leo_early_on ? " ms, early run: " : " ms, daemon: ", what, more };
		for (int i = 0; i < 3; ++i) { leo_u32 m = length(parts[i]); (void)memcpy(text + n, parts[i], m); n += m; }
		if (!(v = number)) break;
		text[n++] = ' ';
		d = 1000000000;
	}
	text[n++] = '\\n';
	text[n] = 0;
	LeoFILE *console = fopen("/dev/console", "w");
	if (!console) return;
	(void)fputs(text, console);
	(void)fclose(console);
}

static void one(Walk *w, const char *path, const Stat *s)
'''),
        ('\t\tresult = got >= h->packed ? DAMAGED : UNREAD;\n', '\t\tresult = got >= h->packed ? DAMAGED : UNREAD;\n\t\tleo_time("card read, bytes", "", got);\n'),
        ('\t\t\tleo_u32 p = 0;\n\t\t\tresult = WHOLE;\n', '\t\t\tleo_u32 p = 0, place = PLACES, before = 0;\n\t\t\tresult = WHOLE;\n\t\t\tleo_time("unpacked, bytes", "", h->raw);\n'),
        ('\t\t\t\t(void)call(OPEN, 0);    /* only to see', '''				leo_u32 now = place_of((const char *)raw + p);
				if (now != place) {
					if (place < PLACES) leo_time("back, files: ", places[place], files - before);
					place = now;
					before = files;
				}
				(void)call(OPEN, 0);    /* only to see'''),
        ('\t\t\t/* the others of a database that is owed;', '\t\t\tif (place < PLACES) leo_time("back, files: ", places[place], files - before);\n\t\t\t/* the others of a database that is owed;'),
        ('static int unpack(const Header *h, leo_u32 at, leo_u32 *count)\n', '''enum { PLACES = sizeof places / sizeof *places };
static leo_u32 place_of(const char *path)               /* only for the log */
{
	for (leo_u32 i = 0; i < PLACES; ++i) {
		leo_u32 k = 0;
		while (places[i][k] && places[i][k] == path[k]) ++k;
		if (!places[i][k] && path[k] == '/') return i;
	}
	return PLACES;
}

static int unpack(const Header *h, leo_u32 at, leo_u32 *count)
'''),
        ('extern void leo_location_keys(void); /* gps.c */\n', '''extern void leo_location_keys(void), leo_location_done(void); /* gps.c */
static int good_save;                  /* the save on the card was one that counts as a start when it is put back */
int leo_save_board(void) { answer.starts = 0; (void)call(OPEN, 0); return answer.starts != 0; }

/* the early run, at its end: 0 = the daemon has to do it again */
int leo_save_give(struct leo_hand *h)
{
	if (!ready || hold || owed) return 0;
	if (to_mark) mark();
	to_mark = 0;
	h->good = (leo_u32)good_save;
	h->half = half;
	h->sequence = sequence;
	h->saved_check = saved_check;
	h->same = (leo_u32)same_screens;
	h->unmarked = (leo_u32)unmarked;
	(void)memcpy(h->wallpaper, wallpaper, sizeof wallpaper);
	return 1;
}

/* the daemon, in place of leo_save_restore: the files are there. The start is counted here if switches.c has not done it */
void leo_save_take(const struct leo_hand *h)
{
	(void)leo_save_kept();                          /* sets storage */
	(void)memcpy(wallpaper, h->wallpaper, sizeof wallpaper);
	half = h->half;
	sequence = h->sequence;
	saved_check = h->saved_check;
	same_screens = (int)h->same;
	unmarked = (int)h->unmarked;
	int unread = call(OPEN, 0) || call(READ, 0);
	read_boot(unread);
	hold = unread != 0;
	fails = counted && sector0.fails ? sector0.fails - 1 : sector0.fails;
	if (h->good && !unread && !counted) write_boot(fails + 1);
	ready = 1;
	leo_location_done();                            /* the early run has set it to off, from here on it is the owner's */
	leo_location_keys();                            /* writes nothing when all is right; should the receiver have come only now */
	say("leo-save: the early run has put everything back, boots that did not settle:", 0, fails);
}
'''),
        ('\troom = (sectors - 1) / 2 - 1;\n', '\troom = (sectors - 1) / 2 - 1;\n\tleo_time("save file found", "", 0);\n'),
        ('\t\tif (!unread && !counted) write_boot(fails + 1);\n', '\t\tgood_save = 1;\n\t\tif (!unread && !counted && !leo_early_on) write_boot(fails + 1);     /* the early run never writes to the card */\n'),
        ('int leo_save_release(void)\n{\n\tif (to_mark) mark();\n\tto_mark = 0;\n\t(void)call(RESTORED, 0);\n',
         'int leo_save_release(void)\n{\n\tif (to_mark) mark();\n\tto_mark = 0;\n\t(void)call(RESTORED, 0);\n\tleo_time("all is back, SpringBoard may start", "", 0);\n'),
    ],
}


def apply(src):
    for name, edits in EDITS.items():
        path = src + '\\' + name
        with open(path, 'rb') as f:
            raw = f.read()
        crlf = b'\r\n' in raw
        t = raw.decode('utf-8').replace('\r\n', '\n')
        for a, b in edits:
            if t.count(a) != 1:
                sys.exit('%s: %d times, not once: %r' % (name, t.count(a), a))
            t = t.replace(a, b)
        with open(path, 'wb') as f:
            f.write((t.replace('\n', '\r\n') if crlf else t).encode('utf-8'))
    for n in ('early.c', 'leo_early.h'):
        shutil.copyfile(HERE + '\\' + n, src + '\\' + n)


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    apply(os.path.abspath(sys.argv[1]))
