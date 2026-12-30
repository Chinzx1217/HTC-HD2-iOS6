r"""apply_kernel.py check | write | undo    processor clock follows the work, 30 Dec 2026. NOT compiled, NOT run.
Boot word leo_freq=1; without it only four calls that return at once are added. New files: leo_freq.h (three places), leo_freq_core.h.
check = every place found once, nothing written. undo takes the edits out; the new headers stay, nobody includes them then.
Do not write while a build runs in the tree."""
import os
import sys
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
X = os.path.join(os.path.dirname(HERE), 'xnu-hd2', 'xnu')
D = 'iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/'
NEW = [('leo_freq.h', 'pexpert/arm/'), ('leo_freq.h', 'bsd/kern/'), ('leo_freq_core.h', 'pexpert/arm/')]
EDITS = [
 ('pexpert/arm/pe_qsd8250_leo.c', """int ios6leo_cpu_dark(int slow)
{
 static int failed;int result=0;
""", """#include "leo_freq_core.h"
int ios6leo_cpu_dark(int slow)
{
 static int failed;int result=0;
 if(leo_fq_on){if(!slow)ios6leo_freq_boost();return 1;} /* leo_freq=1: the dark step is chosen there */
"""),
 ('pexpert/arm/leo_qsd8250_timer.c', """        { extern void ios6leo_sb_idle_wake(void); ios6leo_sb_idle_wake(); }
""", """        { extern void ios6leo_sb_idle_wake(void); ios6leo_sb_idle_wake(); }
        { extern void ios6leo_freq_tick(void); ios6leo_freq_tick(); }
"""),
 ('osfmk/kern/sched_prim.c', """				ios6leo_sb_idle_enter();
		}
#endif
		machine_idle();

		machine_track_platform_idle(FALSE);

		(void)splsched();
""", """				ios6leo_sb_idle_enter();
			extern void ios6leo_freq_idle(int enter);
			ios6leo_freq_idle(1);
		}
#endif
		machine_idle();

		machine_track_platform_idle(FALSE);

		(void)splsched();
#if defined(BOARD_CONFIG_QSD8250_LEO)
		{
			extern void ios6leo_freq_idle(int enter);
			ios6leo_freq_idle(0);
		}
#endif
"""),
 (D + 'IOS6LeoStandby.h', """boolean_t ml_set_interrupts_enabled(boolean_t);
void ios6leo_sb_idle_stats""", """boolean_t ml_set_interrupts_enabled(boolean_t);
int ios6leo_freq_active(void);void ios6leo_freq_boost(void);void ios6leo_freq_flags(uint32_t dark,uint32_t sound,uint32_t cable); /* leo_freq_core.h */
void ios6leo_sb_idle_stats"""),
 (D + 'IOS6LeoStandby.h', """{
 if(!leoSbMask&&!leoSbSlow)return;
""", """{
 ios6leo_freq_boost();
 if(!leoSbMask&&!leoSbSlow)return;
"""),
 (D + 'IOS6LeoStandby.h', """ leo_night_tick();
 if(!leoSbMask&&!leoSbDark&&!leoSbSlow)return;
""", """ leo_night_tick();
 if(ios6leo_freq_active()){                       /* what the clock may not know in an interrupt; the sound every eighth time */
  static uint32_t turn,sound=1;
  if(!(turn++&7U)){uint32_t a[8];ios6leo_audio_engine_status(a);sound=(a[0]&12U)?1U:0U;}
  ios6leo_freq_flags(ios6leo_display_is_dark()?1U:0U,sound,leoSbCable!=0U?1U:0U);
 }
 if(!leoSbMask&&!leoSbDark&&!leoSbSlow)return;
"""),
 (D + 'IOS7LeoHIDTouch.cpp', """ if(down&&!previousDown){++leoInputCount;ios6leo_gl_finger();}
""", """ if(down||previousDown)ios6leo_freq_boost(); /* leo_freq=1 */
 if(down&&!previousDown){++leoInputCount;ios6leo_gl_finger();}
"""),
 (D + 'IOS7LeoHIDTouch.cpp', """extern "C" void ios6leo_sb_awake(void); /* IOS6LeoStandby.h, also the five below */
""", """extern "C" void ios6leo_sb_awake(void); /* IOS6LeoStandby.h, also the five below */
extern "C" void ios6leo_freq_boost(void); /* pexpert/arm/leo_freq_core.h */
"""),
 ('bsd/kern/kern_exec.c', """/*
 * kern.leokeyvib: a short vibration""", """/*
 * kern.leofreq: the processor's clock (pexpert/arm/leo_freq_core.h). Anybody may read, only root may write.
 */
#include "leo_freq.h"
extern int ios6leo_freq_set(const struct leo_freq_set *s);
extern void ios6leo_freq_state(struct leo_freq_state *s);
static int
sysctl_leofreq(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_freq_state out;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_freq_set in;

		if (!kauth_cred_issuser(kauth_cred_get()))
			return (EPERM);
		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (error)
			return (error);
		if (in.version != LEO_FREQ_VERSION || ios6leo_freq_set(&in))
			return (EINVAL);
	}
	ios6leo_freq_state(&out);
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leofreq, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leofreq, "S", "");
/*
 * kern.leokeyvib: a short vibration"""),
]


def build(root, edits, undo):
    files = {}
    for name, old, new in edits:
        path = os.path.join(root, name)
        if path not in files:
            raw = open(path, 'rb').read()
            files[path] = [raw]
        want = new if undo else old                     # some files have both kinds of line ends: take the kind of this place
        crlf = files[path][0].count(want.replace('\n', '\r\n').encode('utf-8')) == 1
        a, b = [(s.replace('\n', '\r\n') if crlf else s).encode('utf-8') for s in (old, new)]
        if undo:
            a, b = b, a
        elif files[path][0].count(b):
            sys.exit(name + ': already in')
        if files[path][0].count(a) != 1:
            sys.exit('%s: place found %d times: %r' % (name, files[path][0].count(a), a[:70]))
        files[path][0] = files[path][0].replace(a, b)
    return files


def run(root, edits, new, doc):
    what = sys.argv[1] if len(sys.argv) > 1 else ''
    if what not in ('check', 'write', 'undo'):
        sys.exit(doc)
    files = build(root, edits, what == 'undo')
    out = {} if what == 'undo' else {os.path.join(root, to, n): open(os.path.join(HERE, 'src', n), 'rb').read() for n, to in new}
    for path, data in out.items():
        if os.path.exists(path) and open(path, 'rb').read() != data and what == 'write':
            print('replaces an older', path)
    if what != 'check':
        out.update({p: f[0] for p, f in files.items()})
        for path, data in out.items():
            with open(path, 'wb') as f:
                f.write(data)
    print(what, 'OK', len(edits), 'edits in', len(files), 'files')


if __name__ == '__main__':
    run(X, EDITS, NEW, __doc__)
