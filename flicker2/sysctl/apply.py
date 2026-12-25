"""apply.py [check | write [my-lock] | undo [my-lock]]   sysctl kern.leosmi (leo_smi.h): "fps smi 0|1" for the settings page.
Needs flicker2 in the tree. One place in bsd\\kern\\kern_exec.c and the new file bsd\\kern\\leo_smi.h. Nothing changes until somebody writes to it.
Undo this one before flicker2."""
import importlib.util
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('flicker2_apply', os.path.dirname(H) + r'\apply.py')
flicker2 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(flicker2)
show3 = flicker2.show3
W = flicker2.W
KERN = show3.X + r'\bsd\kern\kern_exec.c'
HEAD = show3.X + r'\bsd\kern\leo_smi.h'
LAST = 'SYSCTL_PROC(_kern, OID_AUTO, leocheck, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leocheck, "S", "");\n'
EDITS = [(KERN, LAST, LAST + r'''/*
 * kern.leosmi: the pictures of Faster Picture in SMI memory (leo_smi.h, IOS6LeoShow3.h). Anybody may read.
 * Only root and the Settings app may write, 0 or 1. Nothing is stored.
 */
#include "leo_smi.h"
extern int ios6leo_out_smi(int on);
extern int ios6leo_show3_stats(uint32_t out[18]);
static volatile int leo_smi_result;
/* The normal user, and the file this process runs, not only its name. Cydia may have moved /Applications (same rule as leo_cell_is_page). */
static int
leo_smi_from_settings(void)
{
	static const char end[] = "/Preferences.app/Preferences";
	vnode_t vp = current_proc()->p_textvp;
	char *path;
	int len = MAXPATHLEN, n, yes = 0;

	if (kauth_cred_getuid(kauth_cred_get()) != 501 || vp == NULLVP || vnode_getwithref(vp))
		return (0);
	MALLOC_ZONE(path, char *, MAXPATHLEN, M_NAMEI, M_WAITOK);
	if (path != NULL) {
		if (!vn_getpath(vp, path, &len)) {
			n = (int)strlen(path) - (int)(sizeof(end) - 1);
			yes = n > 0 && !strcmp(path + n, end) &&
			    ((n == 13 && !strncmp(path, "/Applications", 13)) || !strncmp(path, "/private/var/stash/", 19));
		}
		FREE_ZONE(path, MAXPATHLEN, M_NAMEI);
	}
	vnode_put(vp);
	return (yes);
}
static int
sysctl_leosmi(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_smi_state out;
	uint32_t s[18];
	int error, bits;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_smi_set in;

		if (!kauth_cred_issuser(kauth_cred_get()) && !leo_smi_from_settings())
			return (EPERM);
		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (error)
			return (error);
		if (in.version != LEO_SMI_VERSION || in.on > 1 || !ios6leo_show3_stats(s))
			return (EINVAL);
		if (in.on && s[14] != 2) {
			leo_smi_result = LEO_SMI_NOT_NOW;
		} else {
			int result = ios6leo_out_smi((int)in.on);

			if (in.on && result)
				(void)ios6leo_out_smi(0);	/* a switch that did not go on is off */
			leo_smi_result = result;
		}
	}
	bzero(&out, sizeof(out));
	out.version = LEO_SMI_VERSION;
	if (ios6leo_show3_stats(s)) {
		bits = ios6leo_out_smi(-1);
		out.have = 1;
		out.wanted = bits & 1;
		out.in_use = bits >> 1 & 1;
		out.last_result = leo_smi_result;
		out.mode = s[14];
	}
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leosmi, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0, sysctl_leosmi, "S", "");
'''),
    # asking never waits for a picture or for the memory test of the first "1": two single words, each whole by itself
    (flicker2.THREE, 'if(!show3Reserved||!presentationLock)return on<0?0:-3;\n    IOLockLock(presentationLock);\n'
     '    if(on<0){on=(smiWanted?1:0)|(ios6leo_panel_smi(-1)?2:0);IOLockUnlock(presentationLock);return on;}\n',
     'if(!show3Reserved||!presentationLock)return on<0?0:-3;\n    if(on<0)return (smiWanted?1:0)|(ios6leo_panel_smi(-1)?2:0);        /* no lock */\n    IOLockLock(presentationLock);\n'),
]


def build(undo=False, start=None):
    was, show3.EDITS = show3.EDITS, EDITS
    try:
        return show3.build(undo, start)
    finally:
        show3.EDITS = was


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    with open(KERN, 'rb') as i:
        there = b'sysctl_leosmi' in i.read()
    if there != (mode == 'undo'):
        sys.exit('NOTHING WRITTEN: it is %s in the tree' % ('already' if there else 'not'))
    with open(flicker2.THREE, 'rb') as i:
        if mode != 'undo' and b'ios6leo_out_smi' not in i.read():
            sys.exit('NOTHING WRITTEN: flicker2 is not in the tree')
    text = build(mode == 'undo')
    with open(H + r'\leo_smi.h', 'rb') as i:
        head = i.read()
    if os.path.exists(HEAD):
        with open(HEAD, 'rb') as i:
            if i.read() != head:
                sys.exit('NOTHING WRITTEN: another leo_smi.h is in the tree')
    print('%d file, all %d places found' % (len(text), len(EDITS)))
    if mode == 'check':
        return
    if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    if mode == 'write':
        with open(HEAD, 'wb') as o:
            o.write(head)
    with open(KERN, 'wb') as o:
        o.write(text[KERN])
    if mode == 'undo' and os.path.exists(HEAD):
        os.remove(HEAD)
    print({'write': 'WRITTEN', 'undo': 'UNDONE'}[mode])


if __name__ == '__main__':
    main()
