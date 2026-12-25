"""fix_load.py [write [my-lock] | undo [my-lock] | out DIR]   On top of apply.py. Without a word: check only.
FM never takes the power from the chip while its patch is being loaded, and the 20 s limit does not run out during a load.
Changes IOS6LeoFM.h and one line of IOS6LeoBluetooth.cpp; only active with leo_fm=1. Written by the merging agent, not by this folder's owner."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
FM, BT = A + 'IOS6LeoFM.h', A + 'IOS6LeoBluetooth.cpp'
EDITS = [
    (FM, "FM_FORCE_MS=2000,FM_TRIES=3};", "FM_FORCE_MS=2000,FM_TRIES=3,FM_CHIP_S=20,FM_LOAD_S=45};"),
    (FM, """static void fm_let_go(void){
 IOLockLock(btLock);fmHold=false;fmHostAt=0;
""", """/* A patch load with several line rates can take over 20 s. It always ends by its own limits, so it is left to finish; fmHold stays meanwhile. */
static void fm_let_go(void){
 const uint64_t start=now();
 IOLockLock(btLock);
 while(btLoading&&now()-start<(uint64_t)FM_LOAD_S*1000000000ULL){IOLockUnlock(btLock);IOSleep(50);IOLockLock(btLock);}
 fmHold=false;fmHostAt=0;
"""),
    (FM, """/* Chip under power with its patch, at most 20 s (the patch load takes some of it). */
static bool fm_chip(void){
 const uint64_t start=now();
 while(now()-start<20000000000ULL&&fm_wanted()){
""", """/* Chip under power with its patch: at most 20 s, and 45 s as long as a patch load is running. */
static bool fm_chip(void){
 const uint64_t start=now();bool loading=false;
 while(now()-start<(uint64_t)(loading?FM_LOAD_S:FM_CHIP_S)*1000000000ULL&&fm_wanted()){
"""),
    (FM, "  fm_force_locked(t);const bool ready=fm_chip_ready_locked(t);\n", "  fm_force_locked(t);const bool ready=fm_chip_ready_locked(t);loading=btLoading;\n"),
    (BT, "  if(fmForce){fmForce=false;pin(PIN_SHUTDOWN_N,0);", "  if(fmForce&&btLoading){if(which==2U)fmForce=false;}                /* a patch load is running: Bluetooth gets the chip that it leaves, fresh as well */\n  else if(fmForce){fmForce=false;pin(PIN_SHUTDOWN_N,0);"),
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
