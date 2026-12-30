r"""apply_page.py check | write | undo  PANEL_FOLDER DAEMON_FOLDER    page and daemon for kern.leofreq, 30 Dec 2026. NOT compiled, NOT run.
Give COPIES of the newest sources, for example copies of cydia\apn-next8\made\panel and release-pack\out\daemon28\src.
No new .c or .m file: HD2FreqPage.inc is included by HD2SettingsController.m, the daemon's part goes into plain.c."""
import os
import sys
sys.dont_write_bytecode = True
from apply_kernel import build, HERE
PANEL = [
 ('HD2SettingsController.m', """#include "HD2ExtrasPage.inc"
""", """#include "HD2ExtrasPage.inc"
#include "HD2FreqPage.inc"
"""),
 ('HD2SettingsController.m', """	unsigned paused = [self hd2Has:SmoothKey] ? _hd2State.spare[0] : 0;
""", """	struct leo_freq_state freq;
	if (FreqAsk(&freq)) {                          /* boot word leo_freq=1 */
		[list addObject:[self hd2Group:nil footer:[self hd2Text:@"FREQ_ROW_NOTE"]]];
		[list addObject:[PSSpecifier preferenceSpecifierNamed:[self hd2Text:@"FREQ_TITLE"] target:self set:NULL get:NULL detail:[HD2FreqController class]
		                                                 cell:[PSTableCell cellTypeFromString:@"PSLinkCell"] edit:Nil]];
	}
	unsigned paused = [self hd2Has:SmoothKey] ? _hd2State.spare[0] : 0;
"""),
 ('texts.py', """LANGUAGES = ('English', 'zh_CN', 'zh_TW', 'Japanese')
""", """from freq_texts import FREQ  # noqa: E402
assert not set(FREQ) & set(NEW)
NEW.update(FREQ)
LANGUAGES = ('English', 'zh_CN', 'zh_TW', 'Japanese')
"""),
]
DAEMON = [
 ('plain.c', """#include "leo_keyvib.h"
""", """#include "leo_keyvib.h"
#include "leo_freq.h"
"""),
 ('plain.c', """MAP, VIB, NAMES };""", """MAP, VIB, F_MIN, F_MAX, F_DARK, F_UP, F_DOWN, F_TRY, F_ON, T_MIN, T_MAX, T_DARK, T_UP, T_DOWN, NAMES };"""),
 ('plain.c', """"CompassMap", "KeyVib" };""", """"CompassMap", "KeyVib",
	"FreqMin", "FreqMax", "FreqDark", "FreqUp", "FreqDown", "FreqTry", "FreqOn", "TryMin", "TryMax", "TryDark", "TryUp", "TryDown" };"""),
 ('plain.c', """/* once a second, after leo-save has put the file back */
void leo_plain_tick(void)
{
""", """/* The processor's clock. Untouched (FreqOn is not 1): nothing is ever written, it stays as it was. A kept setting begins 90 s after the start.
 * FreqTry, only if it was asked for in this start: low five bits 0 = the set Try... for 20 s, then back; else one risky step, which the kernel ends. */
static int freq_send(leo_u32 what, const int *v)
{
	struct leo_freq_set s = { LEO_FREQ_VERSION, what, (leo_u32)v[0], (leo_u32)v[1], (leo_u32)v[2], (leo_u32)v[3], (leo_u32)v[4] };
	if (what == LEO_FREQ_USE && !leo_freq_fits(&s)) return -1;
	return sysctlbyname("kern.leofreq", 0, 0, &s, sizeof s);
}
static void freq_tick(void)
{
	static const int normal[5] = { 10, 26, 10, 70, 200 };       /* the page's "balanced" */
	static int given[5], run[5], on, seconds, tried = -1, trial, wait;
	struct leo_freq_state is;
	leo_size n = sizeof is;
	int v[5], same = on;
	if (seconds < 90) ++seconds;
	if (seconds < SETTLED) { tried = value[F_TRY]; return; }      /* leo-save may still put the file back */
	if (trial) {
		if (--trial == 10 && run[1] > LEO_F_998) (void)freq_send(LEO_FREQ_USE, run);      /* ten seconds held at the step, ten with the load */
		if (trial) return;
		(void)freq_send(LEO_FREQ_OFF, run);
		on = 0;
		return;
	}
	if (value[F_TRY] > 0 && value[F_TRY] != tried) {
		int step = value[F_TRY] & 31;
		tried = value[F_TRY];                                /* once, whatever the answer is */
		if (step) {
			int t[5] = { 0, step, 0, 0, 0 };
			if (on) (void)freq_send(LEO_FREQ_TRY, t);
			return;
		}
		for (int i = 0; i < 5; ++i) run[i] = value[T_MIN + i];
		int held[5] = { run[1], run[1], run[1], run[3], run[4] };
		if (value[F_ON] != 1 && !freq_send(LEO_FREQ_USE, run[1] > LEO_F_998 ? held : run)) trial = LEO_FREQ_SECONDS;
		return;
	}
	if (value[F_ON] != 1) {
		if (on && !freq_send(LEO_FREQ_OFF, given)) on = 0;
		return;
	}
	if (seconds < 90) return;
	for (int i = 0; i < 5; ++i) {
		v[i] = value[F_MIN + i] < 0 ? normal[i] : value[F_MIN + i];
		if (v[i] != given[i]) same = 0;
	}
	if (same) return;
	if (wait) { --wait; return; }                                /* refused before: ask again only every 10 s */
	if (sysctlbyname("kern.leofreq", &is, &n, 0, 0) || n != sizeof is || is.version != LEO_FREQ_VERSION || !is.have || is.failed) { wait = 10; return; }
	if (is.trying) return;
	if (freq_send(LEO_FREQ_USE, v)) { wait = 10; return; }
	for (int i = 0; i < 5; ++i) given[i] = v[i];
	on = 1;
}

/* once a second, after leo-save has put the file back */
void leo_plain_tick(void)
{
"""),
 ('plain.c', """		previewed = value[PREVIEW] > tap;
	}
	if (!left) return;
""", """		previewed = value[PREVIEW] > tap;
	}
	freq_tick();
	if (!left) return;
"""),
]


def main():
    if len(sys.argv) != 4 or sys.argv[1] not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    what, panel, daemon = sys.argv[1:]
    out = {}
    for root, edits, new in ((panel, PANEL, ('leo_freq.h', 'HD2FreqPage.inc', 'freq_texts.py')), (daemon, DAEMON, ('leo_freq.h',))):
        if root == '-':                                 # only the other one
            continue
        out.update({p: f[0] for p, f in build(root, edits, what == 'undo').items()})
        if what != 'undo':
            out.update({os.path.join(root, n): open(os.path.join(HERE, 'src', n), 'rb').read() for n in new})
    if what != 'check':
        for path, data in out.items():
            with open(path, 'wb') as f:
                f.write(data)
    print(what, 'OK', len(PANEL) + len(DAEMON), 'edits')


main()
