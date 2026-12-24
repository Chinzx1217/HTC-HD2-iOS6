"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   GPS for iOS (leo_gps=1) and the serial command `gps` into the kernel tree.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back.
Needs modem\\apply.py in the tree (it is since B2). Places are found by their text, so other changes to the same files do not matter.
Without the boot argument leo_gps nothing of it runs."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
AUD, BT, MOD, SER = A + 'IOS6LeoAudio.cpp', A + 'IOS6LeoBluetooth.cpp', A + 'IOS6LeoModem.h', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
NEW = [(A + n, W + r'\gps\src' + '\\' + n) for n in ('IOS6LeoGPS.h', 'IOS6LeoGPSNode.h')]
END = ' IOLog("leo-bt: registered, %02x:%02x:%02x:%02x:%02x:%02x, transport %u baud\\n",address[0],address[1],address[2],address[3],\n  address[4],address[5],(unsigned)speed);\n}\n'

EDITS = [
    (AUD, 'static void modem_register(void);\n', 'static void modem_register(void);\nstatic void gps_register(void); /* IOS6LeoGPS.h */\nstatic void gps_start_worker(void);\n'),
    (AUD, ' modem_register(); /* Only with leo_modem=1. */\n', ' modem_register(); /* Only with leo_modem=1. */\n gps_register();gps_start_worker(); /* Only with leo_gps. */\n'),
    (AUD, '#include "IOS6LeoModem.h"\n', '#include "IOS6LeoModem.h"\n#include "IOS6LeoGPS.h"\n'),
    # rpcLock now also exists for leo_gps: the command `modem` (AT queries) keeps its own switch
    (MOD, 'static void modem_register(void)\n{\n', 'static bool modemOn;\nstatic void modem_register(void)\n{\n'),
    (MOD, ' if(!enabled||rpcLock)return;\n', ' if(!enabled)return;\n modemOn=true;if(rpcLock)return;\n'),
    (MOD, ' if(!rpcLock){modem_say("modem: off (needs leo_modem=1)\\n");return;}\n', ' if(!rpcLock||!modemOn){modem_say("modem: off (needs leo_modem=1)\\n");return;}\n'),
    (BT, END, END + '#include "IOS6LeoGPSNode.h"\n'),
    (SER, 'void ios6leo_modem_command(const char *rest,void (*emit)(const char *));\n',
     'void ios6leo_modem_command(const char *rest,void (*emit)(const char *));\nvoid ios6leo_gps_command(const char *rest,void (*emit)(const char *));\n'),
    (SER, '  usb_printf(" modem           SIM, signal, operator (reads only)',
     '  usb_printf(" gps             GPS receiver: state | on [S] | sat | off | auto (leo_gps=1)\\n");\n  usb_printf(" modem           SIM, signal, operator (reads only)'),
    (SER, ' }else if(word(line,"modem",&rest)){\n', ' }else if(word(line,"gps",&rest)){\n  ios6leo_gps_command(rest,bt_emit);\n }else if(word(line,"modem",&rest)){\n'),
]


def build(undo):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        end = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', end) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr(old[:60]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main(args):
    undo = args[:1] == ['undo']
    if any(os.path.exists(p) != undo for p, _ in NEW):
        sys.exit('NOTHING WRITTEN: IOS6LeoGPS.h is ' + ('not ' if undo else 'already ') + 'in the tree')
    texts = build(undo)
    print('all places found;', len(texts) + len(NEW), 'files would change')
    new = []
    for p, s in NEW:
        with open(s, 'rb') as f:
            new.append((p, f.read()))
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in list(texts.items()) + new:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in list(texts.items()) + ([] if undo else new):
            with open(p, 'wb') as f:
                f.write(t)
        if undo:
            for p, _ in NEW:
                os.remove(p)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main(sys.argv[1:])
