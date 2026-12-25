"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   the two vibrations at every start of the phone (leo_vib_start=1; default 0 = as before).
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Places are found by their text;
"NO SINGLE MATCH" names a place another patch changed, nothing is written then. Undo puts exactly the old text back.
Changes IOS6LeoAlerts.cpp only, plus one new file. serial: `vib` also shows pulses= and start="""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
AL = A + 'IOS6LeoAlerts.cpp'
NEW, SRC = A + 'IOS6LeoVibStart.h', W + r'\bootvib\kernel\IOS6LeoVibStart.h'
EDITS = [
    ('static uint32_t vibRequests,vibStops,', 'static uint32_t vibPulses,vibRequests,vibStops,'),
    ('OSMemoryBarrier();motorOn=true;callIn(vibGuardCall,ms+300U);', 'OSMemoryBarrier();motorOn=true;++vibPulses;callIn(vibGuardCall,ms+300U);'),
    ('#include "IOS6LeoKeyLight.h"\n', '#include "IOS6LeoVibStart.h"\n#include "IOS6LeoKeyLight.h"\n'),
    (' motorCheck();\n if(ledPolicy<=0&&', ' motorCheck();vibStartTick();\n if(ledPolicy<=0&&'),
    ('ms forced-off=%u bad=%u\\n",started,', 'ms forced-off=%u bad=%u pulses=%u start=%s %u ms\\n",started,'),
    ('(unsigned)vibForced,(unsigned)vibBad);', '(unsigned)vibForced,(unsigned)vibBad,(unsigned)vibPulses,vibStartText(),(unsigned)vsAt);'),
    (' (void)PE_parse_boot_argn("leo_led",&ledPolicy,', ' (void)PE_parse_boot_argn("leo_vib_start",&vibStart,sizeof(vibStart));\n (void)PE_parse_boot_argn("leo_led",&ledPolicy,'),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def write(p, t):
    with open(p, 'wb') as f:
        f.write(t)


def build(undo=False, t=None):
    t, bad = read(AL) if t is None else t, 0
    eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
    for old, new in reversed(EDITS) if undo else EDITS:
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', t.count(a), repr(old[:70]))
            bad = 1
            continue
        t = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return t


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    if os.path.exists(NEW) != undo:
        sys.exit('NOTHING WRITTEN: the new file is ' + ('not ' if undo else 'already ') + 'in the tree')
    t = build(undo)
    print('all places found; IOS6LeoAlerts.cpp would change, 1 new file')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        write(os.path.join(args[1], 'IOS6LeoAlerts.cpp'), t)
        write(os.path.join(args[1], 'IOS6LeoVibStart.h'), read(SRC))
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        write(AL, t)
        if undo:
            os.remove(NEW)
        else:
            write(NEW, read(SRC))
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
