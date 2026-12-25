"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   FM radio in the kernel. Without a word: check only.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.
New files IOS6LeoFM.h (part of IOS6LeoBluetooth.cpp) and IOS6LeoAudioFM.h (part of IOS6LeoAudio.cpp), hooks in both, command `fm`.
Off without boot argument leo_fm=1 (it needs leo_bt=1 and leo_audio=1, which the phone has). files.arm is not changed: short build."""
import os
import sys

F = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(F)
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
BT, AU = A + 'IOS6LeoBluetooth.cpp', A + 'IOS6LeoAudio.cpp'
SERIAL, COPY = W + r'\usb-serial\IOS6LeoUSBSerial.cpp', A + 'IOS6LeoUSBSerial.cpp'   # the build copies the first over the second
NEW = ['IOS6LeoFM.h', 'IOS6LeoAudioFM.h']

EDITS = [
    # ---- Bluetooth driver ----
    (BT, "static bool btLoadOn=true,btNeedLoad,btLoading,btLoader;", """/* FM radio (IOS6LeoFM.h), all false without leo_fm=1. fmHold: FM needs the chip; fmForce: it has power although Bluetooth is off. */
static volatile bool fmOn;static bool fmHold,fmForce,fm_take(void);static volatile uint64_t fmHostAt;static uint64_t btNodeAt;static uint32_t btGen,fmGen;
static void fm_register(IOService *platform);
static bool btLoadOn=true,btNeedLoad,btLoading,btLoader;"""),
    (BT, " if(op!=0x0c35)past(1,(uint16_t)op,0);\n", " if(op!=0x0c35){past(1,(uint16_t)op,0);if(fmOn)fmHostAt=now();}\n"),
    (BT, "bool power=btChipWanted&&!btOffOpen&&(btPower||btUp),resetN=power&&!btResetOpen;",
     "bool power=(btChipWanted||fmHold)&&(!btOffOpen||fmForce)&&(btPower||btUp),resetN=power&&(!btResetOpen||fmForce);"),
    (BT, "pin(PIN_SHUTDOWN_N,1);btTxHold=t+BT_BOOT_MS*1000000ULL;btFrameReset=true;", "pin(PIN_SHUTDOWN_N,1);btTxHold=t+BT_BOOT_MS*1000000ULL;btFrameReset=true;btGen++;"),
    (BT, "if(resetN){btTxHold=t+BT_BOOT_MS*1000000ULL;btFrameReset=true;", "if(resetN){btTxHold=t+BT_BOOT_MS*1000000ULL;btFrameReset=true;btGen++;"),
    (BT, "btStatFound++;past_event();hc_event();}", "btStatFound++;if(!fm_take()){past_event();hc_event();}}"),
    (BT, " if(btTtyOpens||btCtlOpen){IOLockUnlock(btLock);return;}   /* opened again meanwhile */\n",
     " if(btTtyOpens||btCtlOpen||fmHold){IOLockUnlock(btLock);return;}   /* opened again meanwhile */\n"),
    (BT, "  bool want=btTtyOpens||btCtlOpen;\n", "  bool want=btTtyOpens||btCtlOpen||fmHold,fmOnly=!btTtyOpens&&!btCtlOpen;\n"),
    (BT, "  bt_sleep(idle<200U?1U:idle<1000U?10U:40U);", "  bt_sleep(idle<(fmOnly?20U:200U)?1U:idle<1000U?10U:40U);"),
    (BT, " IOLockLock(btLock);\n if(which==0)btWakeOpen=open;", """ IOLockLock(btLock);
 if(fmOn&&which){
  btNodeAt=now();
  if(fmForce){fmForce=false;pin(PIN_SHUTDOWN_N,0);pin(PIN_RESET_N,0);btPower=btResetN=false;IOSleep(20);}   /* Bluetooth comes back: it gets a fresh chip */
 }
 if(which==0)btWakeOpen=open;"""),
    (BT, """ IOLog("leo-bt: registered, transport %u baud\\n",(unsigned)speed);
}
""", """ IOLog("leo-bt: registered, transport %u baud\\n",(unsigned)speed);
 fm_register(platform);                      /* only with leo_fm=1 */
}
#include "IOS6LeoFM.h"
"""),
    # ---- sound ----
    (AU, "static int engWarm;static volatile uint64_t engYieldUntil;\n", """static int engWarm;static volatile uint64_t engYieldUntil;
static volatile uint32_t fmRun; /* IOS6LeoAudioFM.h: number of the run whose output is open for the radio */
"""),
    (AU, "struct LeoRun{", """static volatile bool fmPath,fmSpeaker; /* the FM radio needs the output (IOS6LeoAudioFM.h); it wants the loudspeaker */
struct LeoRun{"""),
    (AU, " run->headset=!run->ear&&jack_in();\n", " run->headset=!run->ear&&jack_in()&&!fmSpeaker;\n"),
    (AU, "moved=jack_in()!=run.headset?moved+1U:0U;", "moved=(jack_in()&&!fmSpeaker)!=run.headset?moved+1U:0U;"),
    (AU, "bool leave=!engWant&&!capTest&&(", "bool leave=!engWant&&!capTest&&!fmPath&&("),
    (AU, "    if(run.speakerOn&&now_ns()-lastData>=(uint64_t)ENG_AMP_IDLE_MS*MS)", """    if(fmPath){lastData=now_ns();if(!run.speakerOn){run.speakerOn=true;rpcNoWait=true;amp_enable(&run,true,false);rpcNoWait=false;}}
    fmRun=fmPath?engStarts:0U;
    if(run.speakerOn&&now_ns()-lastData>=(uint64_t)ENG_AMP_IDLE_MS*MS)"""),
    (AU, "  cap_finish();\n  teardown(&run);\n", "  fmRun=0;\n  cap_finish();\n  teardown(&run);\n"),
    (AU, "  else if(engWant&&engOwner){engState=LEO_AUDIO_STATE_STARTING;", "  else if((engWant&&engOwner)||fmPath){if(!engWant)engHeader[LEO_AUDIO_SHM_WRITE_END]=0;engState=LEO_AUDIO_STATE_STARTING;"),
    (AU, '#include "IOS6LeoGPS.h"\n', '#include "IOS6LeoGPS.h"\n#include "IOS6LeoAudioFM.h"\n'),
    # ---- command ----
    (SERIAL, "void ios6leo_torch_command(int level,char *out,unsigned cap);\n",
     "void ios6leo_torch_command(int level,char *out,unsigned cap);\nvoid ios6leo_fm_command(const char *rest,void (*emit)(const char *));\n"),
    (SERIAL, '  usb_printf(" torch 1|2|3|on|off  camera LED, on = 1; torch s = state\\n");\n',
     '  usb_printf(" torch 1|2|3|on|off  camera LED, on = 1; torch s = state\\n");\n  usb_printf(" fm s            FM radio (leo_fm=1); fm ? = all of it\\n");\n'),
    (SERIAL, ' }else if(word(line,"torch",&rest)){\n', ' }else if(word(line,"fm",&rest)){ios6leo_fm_command(rest,bt_emit);\n }else if(word(line,"torch",&rest)){\n'),
]


def build(undo):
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


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    with open(SERIAL, 'rb') as f, open(COPY, 'rb') as g:
        if f.read() != g.read():
            sys.exit('NOTHING WRITTEN: the two copies of IOS6LeoUSBSerial.cpp differ')
    undo = args[:1] == ['undo']
    texts = build(undo)
    texts[COPY] = texts[SERIAL]
    new = {}
    for n in NEW:
        with open(F + '\\src\\' + n, 'rb') as f:
            new[n] = f.read()
        if not undo and os.path.exists(A + n):
            sys.exit('NOTHING WRITTEN: %s is in the tree already' % n)
    print('all places found;', [os.path.basename(p) for p in texts])
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in list(texts.items()) + list(new.items()):
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for n in NEW:
            if undo:
                if os.path.exists(A + n):
                    os.remove(A + n)
            else:
                with open(A + n, 'wb') as f:
                    f.write(new[n])
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
