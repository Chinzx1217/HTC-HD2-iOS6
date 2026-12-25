"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   SIM state and data connection, modem side (boot argument leo_cell). No argument = only look.

leo_cell=0 or missing: no thread, no memory, nothing sent. 1 = questions only. 2 = also data (dialling, PPP). The radio is switched on
only by typing `cell radio on yes` with leo_cell=2; that is for the owner, each time.
Adds: IOS6LeoCell.h, leo_cell_ppp.h, leo_cell_abi.h (also in bsd\\kern), sysctl kern.leocell, serial command `cell`.
One change to what exists: the `modem` command and `cell` take turns on the AT channel (atOwner).
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back. Places are found by their text.
NOT TESTED ON THE PHONE. Proven, inferred and open points: W\\cell\\NOTES-MODEM.txt"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
AUD, MOD, SER, EXE = A + 'IOS6LeoAudio.cpp', A + 'IOS6LeoModem.h', W + r'\usb-serial\IOS6LeoUSBSerial.cpp', X + r'\bsd\kern\kern_exec.c'
ABI = W + r'\cell\leo_cell_abi.h'
NEW = [(A + 'IOS6LeoCell.h', HERE + r'\src\IOS6LeoCell.h'), (A + 'leo_cell_ppp.h', HERE + r'\src\leo_cell_ppp.h'),
       (A + 'leo_cell_abi.h', ABI), (X + r'\bsd\kern\leo_cell_abi.h', ABI)]

SYSCTL = '''SYSCTL_PROC(_kern, OID_AUTO, leogps, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leogps, "S", "");
'''
EDITS = [
    (AUD, 'static void modem_register(void);\n', 'static void modem_register(void);\nstatic void cell_register(void); /* IOS6LeoCell.h */\n'),
    (AUD, ' modem_register(); /* Only with leo_modem=1. */\n', ' modem_register(); /* Only with leo_modem=1. */\n cell_register(); /* Only with leo_cell. */\n'),
    (AUD, '#include "IOS6LeoGPS.h"\n', '#include "IOS6LeoGPS.h"\n#include "IOS6LeoCell.h"\n'),
    (MOD, 'static LeoChan chAt,chNmea;\n', 'static LeoChan chAt,chNmea;\nstatic volatile UInt32 atOwner; /* chAt is in use: this file or IOS6LeoCell.h */\n'),
    (MOD, '  else if(!chan_open(&chAt,"DS",0,2000))modem_say("modem: AT channel DS did not open (see: modem ch)\\n");\n  else{IOSleep(50);if(modemWhat==3U)modem_ask();else modem_network();}\n',
     '  else if(!OSCompareAndSwap(0,1,&atOwner))modem_say("modem: `cell` is using the AT channel, try again\\n");\n  else{\n'
     '   if(!chan_open(&chAt,"DS",0,2000))modem_say("modem: AT channel DS did not open (see: modem ch)\\n");\n'
     '   else{IOSleep(50);if(modemWhat==3U)modem_ask();else modem_network();}\n   atOwner=0;\n  }\n'),
    (SER, 'void ios6leo_gps_command(const char *rest,void (*emit)(const char *));\n',
     'void ios6leo_gps_command(const char *rest,void (*emit)(const char *));\nvoid ios6leo_cell_command(const char *rest,void (*emit)(const char *));\n'),
    (SER, '  usb_printf(" gps             GPS receiver: state', '  usb_printf(" cell            SIM and data: cell | ask S | apn NAME [USER PASSWORD] | data on|off | roaming on|off | radio off|on (leo_cell=1, 2)\\n");\n'
     '  usb_printf(" gps             GPS receiver: state'),
    (SER, ' }else if(word(line,"gps",&rest)){\n', ' }else if(word(line,"cell",&rest)){\n  ios6leo_cell_command(rest,bt_emit);\n }else if(word(line,"gps",&rest)){\n'),
    (EXE, SYSCTL, SYSCTL + '''/* kern.leocell: SIM, signal, operator and data connection (leo_cell_abi.h, IOS6LeoCell.h). Same rules. No number of the SIM or the phone in it. */
#include "leo_cell_abi.h"
static int
sysctl_leocell(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_cell_state out;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_cell_set in;

		if (!kauth_cred_issuser(kauth_cred_get()))
			return (EPERM);
		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (!error && ios6leo_cell_set(&in))
			error = EINVAL;
		bzero(&in, sizeof(in));
		if (error)
			return (error);
	}
	ios6leo_cell_state(&out);
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leocell, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leocell, "S", "");
'''),
]


def change(texts, undo):
    bad = 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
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
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    there = [os.path.basename(n) for n, _ in NEW if os.path.exists(n)]
    if undo and len(there) != len(NEW) or not undo and there:
        sys.exit('NOTHING WRITTEN: in the tree are ' + (', '.join(there) or 'none') + ' of the new files')
    texts = change({}, undo)
    print('all places found;', len(texts), 'files would change,', len(NEW), 'are new')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in list(texts.items()) + [(n, open(s, 'rb').read()) for n, s in NEW]:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        if undo and any(open(n, 'rb').read() != open(s, 'rb').read() for n, s in NEW):
            print('note: a new file in the tree differed from the one here; it is removed all the same')
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        for n, s in NEW:
            if undo:
                os.remove(n)
            else:
                with open(n, 'wb') as f:
                    f.write(open(s, 'rb').read())
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
