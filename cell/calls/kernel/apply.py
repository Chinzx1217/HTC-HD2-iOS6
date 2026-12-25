"""apply.py [write [my-lock] | undo [my-lock]]   calls and messages, kernel side (boot argument leo_call). No argument = only look.

ORDER  W\\cell\\modem\\apply.py write, W\\cell\\ios\\kernel\\apply.py write (if it is used), then this. Undo in the other order.
leo_call=0 or missing: no thread, no memory, nothing sent. 1 = watch. 2 = also hang up, answer, dial, send. Needs leo_cell as well.
Dialling and sending need `call allow yes` typed on the serial line, once for each.
Adds IOS6LeoCall.h, IOS6LeoVoice.h, leo_calls.h, leo_call_abi.h (also in bsd\\kern), sysctl kern.leocall (root only), serial command `call`.
Changes in what exists: the cell thread also does call_step(); unasked lines of the modem go to it; the playback engine leaves the DSP while
voiceWanted is set, which only a call does. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. NOT TESTED ON THE PHONE."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
CALLS = os.path.dirname(HERE)
W = os.path.dirname(os.path.dirname(CALLS))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
AUD, CELL, SER, EXE = A + 'IOS6LeoAudio.cpp', A + 'IOS6LeoCell.h', W + r'\usb-serial\IOS6LeoUSBSerial.cpp', X + r'\bsd\kern\kern_exec.c'
ABI = CALLS + r'\leo_call_abi.h'
NEW = [(A + n, HERE + '\\' + n) for n in ('IOS6LeoCall.h', 'IOS6LeoVoice.h', 'leo_calls.h')] + [(A + 'leo_call_abi.h', ABI), (X + r'\bsd\kern\leo_call_abi.h', ABI)]

SYSCTL = 'SYSCTL_PROC(_kern, OID_AUTO, leocell, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leocell, "S", "");\n'
CELL_REG = 'static void cell_register(void); /* IOS6LeoCell.h */\n'
EDITS = [
    (AUD, CELL_REG, CELL_REG + 'static void call_register(void); /* IOS6LeoCall.h */\nstatic volatile bool voiceWanted; /* IOS6LeoVoice.h: a call needs the DSP */\n'),
    (AUD, ' cell_register(); /* Only with leo_cell. */\n', ' cell_register(); /* Only with leo_cell. */\n call_register(); /* Only with leo_call. */\n'),
    (AUD, '#include "IOS6LeoCell.h"\n', '#include "IOS6LeoCell.h"\n#include "IOS6LeoCall.h"\n#include "IOS6LeoVoice.h"\n'),
    (AUD, '  IOLockLock(audioLock); /* a running self-test ends within its own bounds */\n',
     '  while(voiceWanted)IOSleep(50); /* playback goes on after the call */\n  IOLockLock(audioLock); /* a running self-test ends within its own bounds */\n'),
    (AUD, '    bool leave=!engWant&&', '    bool leave=voiceWanted||!engWant&&'),
    (CELL, 'static uint64_t cellIn,cellOut;static unsigned cellHidden;\n',
     'static uint64_t cellIn,cellOut;static unsigned cellHidden;\nstatic bool callTalks;                                           /* IOS6LeoCall.h: a call; then NO CARRIER is its end */\n'
     'static void call_bytes(const uint8_t *b,uint32_t n);static bool call_line(const char *line);static unsigned call_step(void);\n'),
    (CELL, 'if(!word[++at]){at=0;cellGone=true;}', 'if(!word[++at]){at=0;if(!callTalks)cellGone=true;}'),
    (CELL, '  }\n  cell_forget(&chAt);\n  if(!chAt.ready)break;\n', '  }\n  call_bytes(chAt.acc,chAt.accLen);\n  cell_forget(&chAt);\n  if(!chAt.ready)break;\n'),
    (CELL, '   else cellHidden++;\n', '   else if(!call_line(line))cellHidden++;\n'),
    (CELL, ' for(;;)cell_nap(cell_step());\n', ' for(;;){const unsigned a=cell_step(),b=call_step();cell_nap(a<b?a:b);}\n'),
    (SER, 'void ios6leo_cell_command(const char *rest,void (*emit)(const char *));\n',
     'void ios6leo_cell_command(const char *rest,void (*emit)(const char *));\nvoid ios6leo_call_command(const char *rest,void (*emit)(const char *));\n'),
    (SER, '  usb_printf(" gps             GPS receiver: state', '  usb_printf(" call            calls and messages: call | watch on|off | hang | allow (leo_call=1, 2; never for emergency calls)\\n");\n'
     '  usb_printf(" gps             GPS receiver: state'),
    (SER, ' }else if(word(line,"cell",&rest)){\n', ' }else if(word(line,"call",&rest)){\n  ios6leo_call_command(rest,bt_emit);\n }else if(word(line,"cell",&rest)){\n'),
    (EXE, SYSCTL, SYSCTL + '''/* kern.leocall: calls and messages (leo_call_abi.h, IOS6LeoCall.h). Reading too is for root only: numbers and texts are in it. */
#include "leo_call_abi.h"
static int
sysctl_leocall(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	union { struct leo_call_set in; struct leo_call_state out; } *u;
	int error = 0;

	if (!kauth_cred_issuser(kauth_cred_get()))
		return (EPERM);
	if (req->newptr != USER_ADDR_NULL && req->newlen != sizeof(u->in))
		return (EINVAL);
	MALLOC(u, void *, sizeof(*u), M_TEMP, M_WAITOK | M_ZERO);
	if (u == NULL)
		return (ENOMEM);
	if (req->newptr != USER_ADDR_NULL) {
		error = SYSCTL_IN(req, &u->in, sizeof(u->in));
		if (!error && ios6leo_call_set(&u->in))
			error = EINVAL;
		bzero(u, sizeof(*u));
	}
	if (!error) {
		ios6leo_call_state(&u->out);
		error = SYSCTL_OUT(req, &u->out, sizeof(u->out));
	}
	bzero(u, sizeof(*u));
	FREE(u, M_TEMP);
	return (error);
}
SYSCTL_PROC(_kern, OID_AUTO, leocall, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leocall, "S", "");
'''),
]


def change(texts, undo):
    bad = 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            if not os.path.exists(path):
                sys.exit('NOTHING WRITTEN: %s is not in the tree (W\\cell\\modem\\apply.py write comes first)' % os.path.basename(path))
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:80]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo']):
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    there = [os.path.basename(n) for n, _ in NEW if os.path.exists(n)]
    if undo and len(there) != len(NEW) or not undo and there:
        sys.exit('NOTHING WRITTEN: in the tree are ' + (', '.join(there) or 'none') + ' of the new files')
    texts = change({}, undo)
    print('all places found;', len(texts), 'files would change,', len(NEW), 'are new')
    if not args:
        return
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for p, t in texts.items():
        with open(p, 'wb') as f:
            f.write(t)
    for n, s in NEW:
        if undo:
            os.remove(n)
        else:
            with open(s, 'rb') as f, open(n, 'wb') as g:
                g.write(f.read())
    print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
