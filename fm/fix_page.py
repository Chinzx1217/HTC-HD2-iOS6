"""fix_page.py [write [my-lock] | undo [my-lock] | out DIR]   On top of apply.py, before or after fix_load.py. Without a word: check only.
Seven more properties of the service leo-fm, for the page FM Radio in Settings: path, aux, calls, setups, serial, check, modem. Only reads memory."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
FM, AU = A + 'IOS6LeoFM.h', A + 'IOS6LeoAudioFM.h'
EDITS = [
    (AU, """/* Path open and kept open, or left to the music again.""", """/* Reads only: serial number and its check in the mailbox, state word of the modem (0x40 = in reset). false: not mapped yet. */
extern "C" bool ios6leo_audio_fm_numbers(uint32_t out[3])
{
 if(!smem)return false;
 out[0]=sr32(DEX+DEX_SERIAL);out[1]=sr32(DEX+DEX_CHECK);out[2]=sr32(0xef230U);return true;
}
/* Path open and kept open, or left to the music again."""),
    (FM, "void ios6leo_audio_fm_state(uint32_t out[6]);\n", "void ios6leo_audio_fm_state(uint32_t out[6]);\nbool ios6leo_audio_fm_numbers(uint32_t out[3]);\n"),
    (FM, """fmService->setProperty("jack",(unsigned long long)s[1],32);
""", """fmService->setProperty("jack",(unsigned long long)s[1],32);
 /* for the page in Settings, only read */
 fmService->setProperty("path",s[0]?1ULL:0ULL,32);fmService->setProperty("aux",fmAuxStatus,32);fmService->setProperty("calls",fmCalls,32);fmService->setProperty("setups",fmSetups,32);
 uint32_t m[3];if(ios6leo_audio_fm_numbers(m)){fmService->setProperty("serial",m[0],32);fmService->setProperty("check",m[1],32);fmService->setProperty("modem",m[2],32);}
"""),
]


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo, texts, bad = args[:1] == ['undo'], {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1:
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    print('all places found')
    if not args:
        return
    if args[0] != 'out' and os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    if args[0] == 'out':
        os.makedirs(args[1], exist_ok=True)
    for p, t in texts.items():
        with open(os.path.join(args[1], os.path.basename(p)) if args[0] == 'out' else p, 'wb') as f:
            f.write(t)
    print('UNDONE' if undo else 'WRITTEN')


main()
