"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   short vibration for the keys of the on-screen keyboard (sysctl kern.leokeyvib).
apply.py search [write [my-lock] | undo [my-lock]]        the other half, for the search page: the hash of the new leo-search.dylib
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Places are found by their text;
"NO SINGLE MATCH" names a place another patch changed, nothing is written then. Undo puts exactly the old text back.
Needs hd2-settings (kern.leohd2) in the tree; before or after keylight and kern.leotest, both work.

Off (level 0) until root writes a level. The tap comes from src\\keyvib.c, linked into leo-back.dylib: out\\leo-back.dylib goes to the
card in place of back-key\\out's. An old library on the new kernel, or the new one on an old kernel, only means: no key vibration.
kern_exec.c: with the page's back-key switch off, apps still start with the library while the level is not 0. After a crash, or
without leo_back_key=1 at boot, they do not, as before.
`search`: the kernel then takes ONLY the new leo-search.dylib, so it and the card must change together.
serial: keyvib [0..3 | tap | ms N]"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
AL, EX, SER = A + 'IOS6LeoAlerts.cpp', X + r'\bsd\kern\kern_exec.c', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'   # kbuild.ps1 copies the last one
K = W + r'\keyvib\kernel' + '\\'
NEW = [(A + 'IOS6LeoKeyVib.h', K + 'IOS6LeoKeyVib.h'), (A + 'leo_keyvib.h', K + 'leo_keyvib.h'), (X + r'\bsd\kern\leo_keyvib.h', K + 'leo_keyvib.h')]
SEARCH = (X + r'\security\leo_search_identity.h', W + r'\search-smooth\out\leo_search_identity.h', W + r'\keyvib\out\leo_search_identity.h')

EDITS = [
    (AL, '/* ---- debug monitor ---- */\nextern "C" void ios6leo_vib_command(', '#include "IOS6LeoKeyVib.h"\n\n/* ---- debug monitor ---- */\nextern "C" void ios6leo_vib_command('),
    (EX, 'static unsigned leo_back_next, leo_back_deaths;\n', '''static unsigned leo_back_next, leo_back_deaths;
static int leo_back_quiet;	/* the page switched the back key off; not a crash, so the library itself is fine */
extern unsigned ios6leo_keyvib_level(void);	/* IOS6LeoKeyVib.h: the same library reports the keys of the keyboard */

static int
leo_back_load(void)
{
	return leo_back_key == 1 || (leo_back_key == 0 && leo_back_quiet && ios6leo_keyvib_level() != 0);
}
'''),
    (EX, '	if (leo_back_key != 1 || (imgp->ip_flags & (IMGPF_INTERPRET | IMGPF_IS_64BIT)))\n', '	if (!leo_back_load() || (imgp->ip_flags & (IMGPF_INTERPRET | IMGPF_IS_64BIT)))\n'),
    (EX, '	if (leo_back_key == 1)\n		for (i = 0; i < LEO_BACK_SLOTS; i++)\n', '	if (leo_back_key == 1 || leo_back_quiet)\n		for (i = 0; i < LEO_BACK_SLOTS; i++)\n'),
    (EX, '		leo_back_deaths = 0;\n		leo_back_key = 1;\n	} else if (value == 0)\n		leo_back_key = 0;\n',
     '''		leo_back_deaths = 0;
		leo_back_key = 1;
		leo_back_quiet = 0;
	} else if (value == 0) {
		if (leo_back_key)
			leo_back_quiet = 1;
		leo_back_key = 0;
	}
'''),
    (EX, '	if (leo_back_key != 1)\n		return;\n	microuptime(&now);\n', '	if (leo_back_key != 1 && !leo_back_quiet)\n		return;\n	microuptime(&now);\n'),
    (EX, '	if (++leo_back_deaths >= (lived ? 2U : 1U))\n		leo_back_key = 0;\n', '	if (++leo_back_deaths >= (lived ? 2U : 1U))\n		leo_back_key = leo_back_quiet = 0;\n'),
    (EX, 'leo_back_key ? "stays on" : "off until the next boot");\n', 'leo_back_key || leo_back_quiet ? "stays on" : "off until the next boot");\n'),
    (EX, 'SYSCTL_PROC(_kern, OID_AUTO, leohd2, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leohd2, "S", "");\n',
     '''SYSCTL_PROC(_kern, OID_AUTO, leohd2, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leohd2, "S", "");
/*
 * kern.leokeyvib: a short vibration for the keys of the on-screen keyboard (IOS6LeoKeyVib.h).
 * Anybody may read, and report a key press; only root sets how strong, 0 = off.
 */
#include "leo_keyvib.h"
extern int ios6leo_keyvib_set(unsigned key, unsigned value);
extern void ios6leo_keyvib_state(struct leo_keyvib_state *s);
static int
sysctl_leokeyvib(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_keyvib_state out;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_keyvib_set in;

		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (error)
			return (error);
		if (in.key != LEO_KEYVIB_TAP && !kauth_cred_issuser(kauth_cred_get()))
			return (EPERM);
		if (in.version != LEO_KEYVIB_VERSION || ios6leo_keyvib_set(in.key, in.value))
			return (EINVAL);
	}
	ios6leo_keyvib_state(&out);
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leokeyvib, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0, sysctl_leokeyvib, "S", "");
'''),
    (SER, 'void ios6leo_vib_command(int ms,char *out,unsigned cap);\n', 'void ios6leo_vib_command(int ms,char *out,unsigned cap);\nvoid ios6leo_keyvib_command(unsigned what,unsigned value,char *out,unsigned cap);\n'),
    (SER, ' }else if(word(line,"vib",&rest)){\n', ''' }else if(word(line,"keyvib",&rest)){
  while(*rest==' ')rest++;
  unsigned what=*rest>='0'&&*rest<='9'?1U:*rest=='t'?2U:*rest=='m'?3U:0U;
  while(what==3U&&*rest&&(*rest<'0'||*rest>'9'))rest++;
  unsigned value=what==1U||what==3U?(unsigned)(parse_number(&rest)&0xffffU):0U;
  char text[200];ios6leo_keyvib_command(what,value,text,sizeof(text));usb_printf("%s",text);
 }else if(word(line,"vib",&rest)){
'''),
    (SER, '  usb_printf(" vib [MS]        motor on for MS', '  usb_printf(" keyvib [0..3|tap|ms N]  vibration of the on-screen keys\\n");\n  usb_printf(" vib [MS]        motor on for MS'),
]


def build(undo=False):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def lock(mine):
    if os.path.exists(W + r'\out\BUILD.lock') and not mine:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')


def search(args):
    place, old, new = SEARCH[0], read(SEARCH[1]), read(SEARCH[2])
    if args[:1] == ['undo']:
        old, new = new, old
    if read(place) != old:
        sys.exit('NOTHING WRITTEN: leo_search_identity.h in the tree is not the expected one')
    if args[:1] in (['write'], ['undo']):
        lock(args[1:] == ['my-lock'])
        with open(place, 'wb') as f:
            f.write(new)
        print('UNDONE' if args[0] == 'undo' else 'WRITTEN: this kernel takes only keyvib\\out\\leo-search.dylib')
    else:
        print('leo_search_identity.h would change')


def main():
    args = sys.argv[1:]
    if args[:1] == ['search'] and args[1:2] in ([], ['write'], ['undo']):
        return search(args[1:])
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    there = [os.path.exists(n) for n, _ in NEW]
    if undo and not all(there) or not undo and any(there):
        sys.exit('NOTHING WRITTEN: the new files are ' + ('not ' if undo else 'already ') + 'in the tree')
    texts = build(undo)
    print('all places found;', len(texts), 'files would change,', len(NEW), 'new')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in list(texts.items()) + [(n, read(s)) for n, s in NEW]:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        lock(args[1:] == ['my-lock'])
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        for n, s in NEW:
            if undo:
                os.remove(n)
            else:
                with open(n, 'wb') as f:
                    f.write(read(s))
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
