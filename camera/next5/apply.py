"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   sysctl kern.leocamtest: the camera test for the page "HTC HD2".
Goes on a tree with next4 (camera: clamp check). Without a word: check only. Four files changed, two new ones (one of them in two places).
Nothing runs at boot. The typed commands stay as they are. No new pin, clock, modem or camera register access: the page starts the same steps."""
import os
import sys

N = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(N))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
B = X + r'\bsd\kern' + '\\'
CAM, DEV, TOUCH, EX = A + 'IOS6LeoCamera.h', A + 'IOS6LeoCameraDevice.h', A + 'IOS7LeoHIDTouch.cpp', B + 'kern_exec.c'
NEW = [(A + 'leo_camtest.h', N + r'\leo_camtest.h'), (B + 'leo_camtest.h', N + r'\leo_camtest.h'), (A + 'IOS6LeoCameraTest.h', N + r'\IOS6LeoCameraTest.h')]
EX_LAST = 'SYSCTL_PROC(_kern, OID_AUTO, leocheck, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leocheck, "S", "");\n'

EDITS = [
    (CAM, ' * picture block after a start is always one that was typed, never the app\'s.\n',
     ' * picture block after a start is always one that was typed, or tapped on the settings\n * page (IOS6LeoCameraTest.h), never the app\'s.\n'),
    (CAM, 'static const LeoCamTaker *camTaker;static uint64_t camStartLimit;\n', '''static const LeoCamTaker *camTaker;static uint64_t camStartLimit;
static const LeoCamTaker *camTestTaker;                             /* the settings page: only its quit is used, for the next ios6leo_camera_run */
/* how far the last step came, for the settings page. at: 1 chip, 2 clocks, 3 picture block answered, 4 sensor streams */
static struct{unsigned at,good,whole,frames,untouched,guard;bool nomemory;}camSeen;
'''),
    (CAM, ' return camFound=true;\n', ' camSeen.at=1;return camFound=true;\n'),
    (CAM, ' return known;\n}\n', ' if(known)camSeen.at=2;\n return known;\n}\n'),
    (CAM, 'the block does not answer, nothing written\\n",(unsigned)version);return false;}\n',
     'the block does not answer, nothing written\\n",(unsigned)version);return false;}\n camSeen.at=3;\n'),
    (CAM, ' IOSleep(100);return cam_pixel_clock();\n', ' IOSleep(100);if(!cam_pixel_clock())return false;\n camSeen.at=4;return true;\n'),
    (CAM, '  if(!vfe_start(e,0))return false;\n  IOSleep(150);\n  uint32_t irq=vfe_read(0x20);cam_status(e);\n  if((irq&0xaU)==0xaU&&!(irq&1U))good=true;\n',
     '  if(cam_quit()||!vfe_start(e,0))return false;\n  IOSleep(150);\n  uint32_t irq=vfe_read(0x20),size=vfe_read(0x134);cam_status(e);\n'
     '  if((irq&0xaU)==0xaU&&!(irq&1U)){good=true;camSeen.good|=1U<<e;if((size&0x3fffU)==1296U&&(size>>16&0x3fffU)==972U)camSeen.whole|=1U<<e;}\n'),
    (CAM, ' cam_say("words not written=%u of %u,', ' camSeen.untouched=untouched;camSeen.guard=guard;\n cam_say("words not written=%u of %u,'),
    (CAM, ' cam_status(edges);cam_say("frames=%u\\n",frames);\n', ' camSeen.frames=frames;cam_status(edges);cam_say("frames=%u\\n",frames);\n'),
    (CAM, ' camEmit=emit;int result=-2;\n', ' camEmit=emit;int result=-2;bzero(&camSeen,sizeof(camSeen));camTaker=camTestTaker;\n'),
    (CAM, '  if(stage==3&&!buffer)cam_say("no %u KB in one piece\\n",(unsigned)(CAM_BYTES/1024U));\n',
     '  if(stage==3&&!buffer){camSeen.nomemory=true;cam_say("no %u KB in one piece\\n",(unsigned)(CAM_BYTES/1024U));}\n'),
    (CAM, '   cam_off();result=ok?0:-3;\n', '   camTaker=0;cam_off();result=ok?0:-3;\n'),
    (CAM, ' camEmit=0;OSMemoryBarrier();camBusy=0;return result;\n', ' camEmit=0;camTaker=camTestTaker=0;OSMemoryBarrier();camBusy=0;return result;\n'),
    (DEV, 'extern "C" void thread_terminate_self(void);\n', '''extern "C" void thread_terminate_self(void);
#include "leo_camtest.h"
#if LEO_CAMTEST_KEEP
static void ct_load(void);static bool ct_app_begins(void);static void ct_app_ended(void); /* IOS6LeoCameraTest.h */
#endif
'''),
    (DEV, ' if(camStuck)return kIOReturnOffline;\n', '''#if LEO_CAMTEST_KEEP
 ct_load();                                                            /* the permission of an earlier start */
#endif
 if(camStuck)return kIOReturnOffline;
'''),
    (DEV, ' unsigned why=cam_session(&taker);\n', '''#if LEO_CAMTEST_KEEP
 unsigned why=CAM_END_START;
 if(ct_app_begins()){why=cam_session(&taker);ct_app_ended();}
#else
 unsigned why=cam_session(&taker);
#endif
'''),
    (TOUCH, '#include "IOS6LeoCameraDevice.h" /* the same for the camera app */\n',
     '#include "IOS6LeoCameraDevice.h" /* the same for the camera app */\n#include "IOS6LeoCameraTest.h" /* and for the settings page */\n'),
    (EX, EX_LAST, EX_LAST + '''/*
 * kern.leocamtest: the camera test of the page "HTC HD2" (leo_camtest.h). Anybody may read the state. Only Apple's Settings app
 * may start a step or take the test picture: the normal user and the program file itself, also where Cydia may have moved it.
 */
#include "leo_camtest.h"
extern int ios6leo_camtest_set(unsigned key, unsigned value);
extern int ios6leo_camtest_picture(unsigned part, uint8_t *out);
extern void ios6leo_camtest_state(struct leo_camtest_state *s);
static int
leo_camtest_caller(void)
{
	static const char end[] = "/Preferences.app/Preferences";
	proc_t p = current_proc();
	vnode_t vp;
	char *path;
	int len = MAXPATHLEN, n, ok = 0;

	if (kauth_cred_getuid(kauth_cred_get()) != 501)
		return (0);
	proc_lock(p);
	vp = p->p_textvp;
	proc_unlock(p);
	if (vp == NULLVP || vnode_getwithref(vp))
		return (0);
	MALLOC(path, char *, MAXPATHLEN, M_TEMP, M_WAITOK);
	if (path != NULL) {
		if (!vn_getpath(vp, path, &len)) {
			n = (int)strlen(path) - (int)(sizeof(end) - 1);
			ok = n > 0 && !strncmp(path + n, end, sizeof(end)) &&
			    ((n == 13 && !strncmp(path, "/Applications", 13)) || !strncmp(path, "/private/var/stash/", 19));
		}
		FREE(path, M_TEMP);
	}
	vnode_put(vp);
	return (ok);
}
static int
sysctl_leocamtest(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_camtest_state out;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_camtest_set in;

		if (!leo_camtest_caller())
			return (EPERM);
		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (error)
			return (error);
		if (in.version != LEO_CAMTEST_VERSION)
			return (EINVAL);
		if (in.key == LEO_CK_PICTURE) {
			uint8_t *part;

			if (req->oldlen < LEO_CAMTEST_PART)
				return (EINVAL);
			MALLOC(part, uint8_t *, LEO_CAMTEST_PART, M_TEMP, M_WAITOK);
			if (part == NULL)
				return (ENOMEM);
			error = ios6leo_camtest_picture(in.value, part) ? EINVAL : SYSCTL_OUT(req, part, LEO_CAMTEST_PART);
			bzero(part, LEO_CAMTEST_PART);
			FREE(part, M_TEMP);
			return (error);
		}
		if (ios6leo_camtest_set(in.key, in.value))
			return (EINVAL);
	}
	ios6leo_camtest_state(&out);
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leocamtest, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0, sysctl_leocamtest, "S", "");
'''),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def texts(undo):
    got, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        t = got.setdefault(path, read(path))
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:80]))
            bad = 1
            continue
        got[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return got


def main(args):
    what = args[0] if args else 'check'
    if what not in ('check', 'write', 'undo', 'out') or (what == 'out' and len(args) != 2):
        sys.exit(__doc__)
    undo = what == 'undo'
    if any(os.path.exists(n) != undo for n, _ in NEW):
        sys.exit('NOTHING WRITTEN: the new files are %sin the tree' % ('not all ' if undo else 'already '))
    new = texts(undo)
    if what == 'out':
        os.makedirs(args[1], exist_ok=True)
        for p, t in [*new.items(), *((n, read(s)) for n, s in NEW)]:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    if what in ('write', 'undo'):
        lock = W + r'\out\BUILD.lock'
        if os.path.exists(lock) and (len(args) < 2 or args[1] not in open(lock, errors='replace').read()):
            sys.exit('BUILD.lock belongs to somebody else: ' + open(lock, errors='replace').read())
        for p, t in [*new.items(), *([] if undo else ((n, read(s)) for n, s in NEW))]:
            with open(p, 'wb') as f:
                f.write(t)
        for n, _ in NEW if undo else ():
            os.remove(n)
    print(what, 'OK', [os.path.basename(p) for p in new], '+', [os.path.basename(n) for n, _ in NEW])


if __name__ == '__main__':
    main(sys.argv[1:])
