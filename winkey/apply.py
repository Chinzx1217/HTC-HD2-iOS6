"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   the Windows key (matrix column GPIO 32, row GPIO 42), for the kernel after B9.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Places are found by their text;
"NO SINGLE MATCH" names a place another patch changed, nothing is written then. Undo puts exactly the old text back.

Until now that key was wired but never looked at. The kernel now debounces it like the others and sends DOWN, HELD (0.5 s) and UP
to whoever listens to the service (leo_winkey.h). Home, power, back, green and volume keep their code. Nobody listens = nothing happens.
sysctl kern.leowinkey: state for the page; the ringer turns through the green key's own code, so both keys always agree.

It also replaces security\\leo_search_identity.h: the kernel then takes ONLY winkey\\out\\leo-search.dylib. Kernel and card belong
together. One of them alone is safe: the library is then not used (no Windows key, no smooth search), everything else runs."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
KEYS, HID, EX = A + 'IOS6LeoButtons.h', A + 'IOS7LeoHIDTouch.cpp', X + r'\bsd\kern\kern_exec.c'
K = W + r'\winkey\kernel\leo_winkey.h'
NEW = [(A + 'leo_winkey.h', K), (X + r'\bsd\kern\leo_winkey.h', K)]
IDENTITY = (X + r'\security\leo_search_identity.h', W + r'\search-smooth\out\leo_search_identity.h', W + r'\winkey\out\leo_search_identity.h')

EDITS = [
    (KEYS, ' uint64_t since[7],lastSample;', ' uint64_t since[8],lastSample;'),
    (KEYS, '  ((raw&(1U<<6))?64U:0U); /* back key: column GPIO31, row GPIO42 */\n for(unsigned i=0;i<7;i++){\n',
     '  ((raw&(1U<<6))?64U:0U)| /* back key: column GPIO31, row GPIO42 */\n  ((raw&(1U<<3))?128U:0U); /* Windows key: column GPIO32, row GPIO42 */\n for(unsigned i=0;i<8;i++){\n'),
    (HID, '#define LEO_BACK_MESSAGE iokit_vendor_specific_msg(0x1eb)\n', '''#define LEO_BACK_MESSAGE iokit_vendor_specific_msg(0x1eb)
/* The Windows key is told the same way, to the library inside SpringBoard (winkey/src/winkey.c). */
#include "leo_winkey.h"
static uint64_t leoWinSince;static bool leoWinHeld;
static volatile uint32_t leoWinPresses,leoWinHolds,leoRingerWish;
extern "C" void ios6leo_winkey_counts(unsigned *presses,unsigned *holds){*presses=leoWinPresses;*holds=leoWinHolds;}
extern "C" void ios6leo_winkey_ringer(void){leoRingerWish=1;} /* the next poll does it, 20 ms */
'''),
    (HID, 'oldKeys=mask;bool backPressed=false;\n', 'oldKeys=mask,winTold=0;bool backPressed=false;\n'),
    (HID, '  backPressed=(mask&64U) && !oldBack && leo_back_key==1;\n', '''  backPressed=(mask&64U) && !oldBack && leo_back_key==1;
  if((mask^oldKeys)&128U){
   if(mask&128U){leoWinSince=sampledNs;leoWinHeld=false;++leoWinPresses;winTold=LEO_WINKEY_DOWN;}else winTold=LEO_WINKEY_UP;
  }else if((mask&128U) && !leoWinHeld && sampledNs-leoWinSince>=LEO_WINKEY_HOLD_MS*1000000ULL){leoWinHeld=true;++leoWinHolds;winTold=LEO_WINKEY_HELD;}
'''),
    (HID, '''  if(packetLogs<8U){++packetLogs;IOLog("IOS6LEO BUTTONS GPIO raw=%x''', '''  if(opened && leoRingerWish && leo_button_ringer(&buttonFIFO,leoRingerOn^1U,buttonSampleAbsolute,getRegistryEntryID())){leoRingerWish=0;leoRingerOn^=1U;}
  if(packetLogs<8U){++packetLogs;IOLog("IOS6LEO BUTTONS GPIO raw=%x'''),
    (HID, ' if(backPressed)messageClients(LEO_BACK_MESSAGE,0,0);\n', ' if(backPressed)messageClients(LEO_BACK_MESSAGE,0,0);\n if(winTold)messageClients(winTold,0,0);\n'),
    (EX, 'static unsigned leo_search_crashes;\n', 'static unsigned leo_search_crashes;\nstatic int leo_winkey_ready;	/* that SpringBoard hears the Windows key */\n'),
    (EX, '	leo_search_pid = 0;\n	microuptime(&now);\n', '	leo_search_pid = 0;\n	leo_winkey_ready = 0;\n	microuptime(&now);\n'),
    (EX, 'SYSCTL_PROC(_kern, OID_AUTO, leohd2, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leohd2, "S", "");\n',
     '''SYSCTL_PROC(_kern, OID_AUTO, leohd2, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leohd2, "S", "");
/*
 * kern.leowinkey: the Windows key (IOS7LeoHIDTouch.cpp). Anybody may read the state.
 * Only the SpringBoard that runs our library may write: no app can turn the ringer.
 */
#include "leo_winkey.h"
extern void ios6leo_winkey_counts(unsigned *presses, unsigned *holds);
extern void ios6leo_winkey_ringer(void);
static int
sysctl_leowinkey(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_winkey_state out;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_winkey_set in;

		if (!leo_search_pid || proc_selfpid() != leo_search_pid)
			return (EPERM);
		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (error)
			return (error);
		if (in.version != LEO_WINKEY_VERSION)
			return (EINVAL);
		if (in.key == LEO_WINKEY_LISTEN && in.value == 1)
			leo_winkey_ready = 1;
		else if (in.key == LEO_WINKEY_RINGER && in.value == 0)
			ios6leo_winkey_ringer();
		else
			return (EINVAL);
	}
	bzero(&out, sizeof(out));
	out.version = LEO_WINKEY_VERSION;
	out.ready = leo_winkey_ready;
	ios6leo_winkey_counts(&out.presses, &out.holds);
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leowinkey, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0, sysctl_leowinkey, "S", "");
'''),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def build(undo=False):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        t = texts.setdefault(path, read(path) if path not in texts else b'')
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    place, old, new = IDENTITY
    if undo:
        old, new = new, old
    if read(place) != read(old):
        sys.exit('NOTHING WRITTEN: leo_search_identity.h in the tree is not the expected one (another leo-search.dylib was chosen)')
    texts[place] = read(new)
    return texts


def main():
    args = sys.argv[1:]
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
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        for n, s in NEW:
            if undo:
                os.remove(n)
            else:
                with open(n, 'wb') as f:
                    f.write(read(s))
        print('UNDONE' if undo else 'WRITTEN: this kernel takes only winkey\\out\\leo-search.dylib')


if __name__ == '__main__':
    main()
