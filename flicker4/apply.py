"""apply.py [check | write [my-lock] | undo [my-lock]]   No Flicker from the start (leo_smi=1). Needs show3 + flicker2 in the tree; undo it before them.

Phone, 26 Dec, kernel D6160991: "smi wanted 1", but the outputs stayed in ordinary memory. ios7lab_smi_apply ran once, when Faster Picture was
switched on; at that moment the scaler had not shown its first picture (ios6leo_ppp_show3() = 0), so the answer was -3, and nobody asked again.
Now a wish that is not fulfilled is tried again every 60th picture, at most 20 times, only while the panel is lit and mode 2 works.
The way is that of "fps smi 1": presentationLock held, nothing on its way. A failed memory or scaler test (-4) ends it, as before."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
if len(sys.argv) > 2 and sys.argv[1] == 'at':
    A = sys.argv[2]
    del sys.argv[1:3]
S, D = A + r'\IOS6LeoShow3.h', A + r'\IOS7LeoDisplay.cpp'
EDITS = [
    (S, '''    return want==ios6leo_panel_smi(-1)?0:ios6leo_panel_smi(want);
}
''', '''    return want==ios6leo_panel_smi(-1)?0:ios6leo_panel_smi(want);
}
extern "C" int ios6leo_display_is_dark(void);
static unsigned smiTries,smiPictures;                                  /* presentationLock */
/* SwapEnd, under presentationLock: when Faster Picture was switched on the scaler was not ready yet, so ask again later */
static void ios7lab_smi_again(void)
{
    if(!smiTries||!smiWanted||asyncMode!=2||asyncDegraded||ios6leo_display_is_dark()||++smiPictures<60U)return;
    smiPictures=0;--smiTries;
    IOLockLock(asyncLock);while(asyncBusy)IOLockSleep(asyncLock,&asyncBusy,THREAD_UNINT);IOLockUnlock(asyncLock);
    const int result=ios7lab_smi_apply();
    if(result!=-3)smiTries=0;
    IOLog("IOS6LEO No Flicker: tried again, result=%d, in use=%d\\n",result,ios6leo_panel_smi(-1));
}
'''),
    (D, '    (void)ios7lab_smi_apply(); /* nothing unless leo_smi=1 or "fps smi 1" */\n',
     '    smiPictures=0;smiTries=ios7lab_smi_apply()==-3?20U:0U; /* nothing unless leo_smi=1 or "fps smi 1" */\n'),
    (D, '''    if(asyncEnabled){
        /* The worker owns staging, PPP and the MDP until it reports idle. */
''', '''    if(asyncEnabled){
        ios7lab_smi_again();
        /* The worker owns staging, PPP and the MDP until it reports idle. */
'''),
]


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    texts = {}
    for path, old, new in EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        nl = b'\n'                                                   # the files have both line ends; take the one of this place
        if texts[path].count((new if mode == 'undo' else old).encode()) != 1:
            nl = b'\r\n'
        a, b = (t.encode().replace(b'\n', nl) for t in ((new, old) if mode == 'undo' else (old, new)))
        if texts[path].count(a) != 1:
            sys.exit('NOTHING WRITTEN: a place in %s was found %d times' % (os.path.basename(path), texts[path].count(a)))
        texts[path] = texts[path].replace(a, b)
    if mode == 'check':
        return print('OK, all places found; nothing written')
    if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for path, t in texts.items():
        with open(path, 'wb') as f:
            f.write(t)
    print('UNDONE' if mode == 'undo' else 'WRITTEN')


main()