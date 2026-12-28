"""quiet.py bar|save|helpers SRC check|write|undo      for "sim": SRC = the folder daemon-src that is built.
bar   statusbar.c: the status bar message goes to SpringBoard only when something changed, for two minutes after SpringBoard was started again, and
      every 10 minutes to be sure. Before: every 10 seconds, always. An old kernel without kern.leocheck: as before.
save  save.c, PROPOSAL, not agreed for a build yet: with permanent storage look every 60 s (not 5) and save at most every 10 minutes (not 1). At
      power-off it is saved as before, without permanent storage everything is as before. The files themselves are on the storage at once in both cases;
      only the second copy, HD2SAVE.BIN (for a start without the storage), can be up to 10 minutes older after a pulled battery.
helpers  helpers.c: a program of ours that is not installed is not tried at all. Before: one fork and "error=2" for each of them, once in a start.
      leo-music is out of the start table (28 Dec): never at boot, only when it is needed (its library starts it when Music opens)."""
import os
import sys

EDITS = {'bar': ('statusbar.c', [
    ('#include "leo_cellbar_look.h"\n', """#include "leo_cellbar_look.h"
#include "leo_check.h"
extern int sysctlbyname(const char *, void *, leo_size *, void *, leo_size);
"""),
    ('REPOST_TICKS = 10 /* SpringBoard forgets it when it restarts */ };\n', """REPOST_TICKS = 10 /* SpringBoard forgets it when it restarts */,
       REPOST_AFTER = 12, REPOST_ANYWAY = 60 /* rounds of REPOST_TICKS */ };
"""),
    ('/* Called once a second by the daemon\'s loop.', """/* The same message once more? Asked every REPOST_TICKS. Only SpringBoard's restart makes it necessary, and the kernel counts those. */
static int again(void)
{
	static struct leo_check_state k;
	static leo_u32 starts;
	static int after = REPOST_AFTER, quiet;
	leo_size n = sizeof k;
	if (sysctlbyname("kern.leocheck", &k, &n, 0, 0) || n != sizeof k || k.version != LEO_CHECK_VERSION) return 1;
	if (k.board_starts != starts) { starts = k.board_starts; after = REPOST_AFTER; }
	if (after) --after;
	else if (++quiet < REPOST_ANYWAY) return 0;
	quiet = 0;
	return 1;
}

/* Called once a second by the daemon's loop."""),
    ('	if (same && (!something || ++age < REPOST_TICKS)) return online;\n', """	if (same) {
		if (!something || ++age < REPOST_TICKS) return online;
		if (!again()) { age = 0; return online; }
	}
""")]),
    'helpers': ('helpers.c', [
        ('	{ "/usr/sbin/leo-music", 60, 0, 0 },\n', '	/* leo-music is not here: never at boot, only when it is needed */\n'),
        ('		if (helpers[i].starts >= STARTS || ticks < helpers[i].after) continue;\n',
         '		if (helpers[i].starts >= STARTS || ticks < helpers[i].after) continue;\n		if (access(helpers[i].path, 0)) { helpers[i].starts = STARTS; continue; }        /* not installed */\n')]),
    'save': ('save.c', [
        ('SCAN_TICKS = 5, REST_TICKS = 60, ', 'SCAN_TICKS = 5, REST_TICKS = 60, STORED_SCAN = 60, STORED_REST = 600, '),
        ('	if (hold || (!last && ticks % SCAN_TICKS)) return;\n', '	if (hold || (!last && ticks % (storage ? STORED_SCAN : SCAN_TICKS))) return;\n'),
        ('		rest = REST_TICKS;\n', '		rest = storage ? STORED_REST : REST_TICKS;\n')])}


def change(b, edits, undo):
    end = b'\r\n' if b'\r\n' in b else b'\n'
    for x, y in (reversed(edits) if undo else edits):
        x, y = (t.encode().replace(b'\n', end) for t in ((y, x) if undo else (x, y)))
        if b.count(x) != 1:
            sys.exit('NOTHING WRITTEN: %d times: %r' % (b.count(x), x[:80]))
        b = b.replace(x, y)
    return b


if __name__ == '__main__':
    if len(sys.argv) != 4 or sys.argv[1] not in EDITS or sys.argv[3] not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    name, edits = EDITS[sys.argv[1]]
    p = os.path.join(sys.argv[2], name)
    b = open(p, 'rb').read()
    new = change(b, edits, sys.argv[3] == 'undo')
    if change(new, edits, sys.argv[3] != 'undo') != b:
        sys.exit('NOTHING WRITTEN: the way back does not give the same bytes')
    if sys.argv[3] != 'check':
        open(p, 'wb').write(new)
    print(name, 'checked' if sys.argv[3] == 'check' else sys.argv[3])
