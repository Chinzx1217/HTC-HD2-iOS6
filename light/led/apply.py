"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   notification light: the blink is made here (green on / off), not by the microP.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Places are found by their text;
"NO SINGLE MATCH" names a place another patch changed, nothing is written then. Undo puts exactly the old text back.
Off without leo_led as before (only the command `led` works then).
serial: led blink = ours, led chip = the microP's slow blink (0x51 {0,3}), led fast = its fast one ({0,4}); each 30 s"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
AL, T, H = A + 'IOS6LeoAlerts.cpp', A + 'leo_touch_transport.c', A + 'IOS7LeoTouchTransport.h'
SER = W + r'\usb-serial\IOS6LeoUSBSerial.cpp'  # kbuild.ps1 copies it into the tree

EDITS = [
    (AL, ' * 0 off, 1 green, 2 amber, 3 slow green blink made by the microP itself.\n',
     ''' * 0 off, 1 green, 2 amber; 3 and 4 are blinks made by the microP itself (every 6
 * and 2 s says Linux). 3 gave no light on the phone, so the blink is made here:
 * green for one tick of a second, then off for two (`led`, check page) or four.
'''),
    (AL, ' *   notification       slow green blink, only while the screen is off\n', ' *   notification       green blink, only while the screen is off\n'),
    (AL, ''' * One write per change of state, one attempt, never while a finger is down;
 * after a bus error nothing for a minute.
''', ''' * One write per change of state, one attempt, never while a finger is down;
 * after a bus error again in the next second, after three nothing for a minute.
'''),
    (AL, 'enum{LED_OFF,LED_GREEN,LED_AMBER,LED_BLINK,LED_NONE=255};\n',
     'enum{LED_OFF,LED_GREEN,LED_AMBER,LED_BLINK,LED_CHIP,LED_CHIP_FAST,LED_NONE=255}; /* CHIP: made by the microP, serial only */\nstatic unsigned ledBeat,ledMisses;\n'),
    (AL, ''' ledWant=want;
 if(want==ledApplied||now<ledRetryNs)return;
 int r=ios6leo_hardware_led(want);ledLastResult=r;
 if(!r){ledApplied=want;++ledWrites;}
''', ''' ledWant=want;
 const bool blink=want==LED_BLINK;
 if(!blink)ledBeat=0;else want=ledBeat%(ledManual==LED_BLINK?3U:5U)?LED_OFF:LED_GREEN;
 if(want==ledApplied){if(blink)++ledBeat;return;}
 if(now<ledRetryNs)return;
 int r=ios6leo_hardware_led(want==LED_CHIP?3U:want==LED_CHIP_FAST?4U:want);ledLastResult=r;
 if(!r){ledApplied=want;++ledWrites;ledMisses=0;if(blink)++ledBeat;}   /* not sent: the same step again */
'''),
    (AL, ' else{++ledErrors;ledApplied=LED_NONE;ledRetryNs=now+60000000000ULL;}   /* leave the bus alone for a minute */\n',
     ' else{++ledErrors;ledApplied=LED_NONE;if(++ledMisses>=3U){ledMisses=0;ledRetryNs=now+60000000000ULL;}}   /* leave the bus alone for a minute */\n'),
    (AL, ' const unsigned shown=ledApplied;\n', ' const unsigned shown=ledWant==LED_BLINK&&ledApplied<=LED_GREEN?(unsigned)LED_BLINK:ledApplied;\n'),
    (AL, '/* mode 0..3 = off green amber blink for 30 s, 254', '/* mode 0..5 = off green amber blink chip chip-fast for 30 s, 254'),
    (AL, ' static const char *const names[4]={"off","green","amber","blink"};\n if(mode<4U){',
     ' static const char *const names[6]={"off","green","amber","blink","chip","chip-fast"};\n if(mode<6U){'),
    (AL, 'ledPolicy,ledWant<4U?names[ledWant]:"-",ledApplied<4U?names[ledApplied]:"-",ledManual<4U?names[ledManual]:"-",',
     'ledPolicy,ledWant<6U?names[ledWant]:"-",ledApplied<6U?names[ledApplied]:"-",ledManual<6U?names[ledManual]:"-",'),
    (T, ' if(!s||mode>3U)return LEO_TOUCH_ARGUMENT;\n r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;\n r=auxiliary_complete(s,0x66U,auxiliary_write_once(s,0x66U,0x51U,data,2U));\n',
     ' if(!s||mode>4U)return LEO_TOUCH_ARGUMENT;\n r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;\n r=auxiliary_complete(s,0x66U,auxiliary_write_once(s,0x66U,0x51U,data,2U));\n'),
    (H, '/* Notification light, microP command 0x51 {0, mode 0..3}, same rules as above. */', '/* Notification light, microP command 0x51 {0, mode 0..4}, same rules as above. */'),
    (SER, ":rest[0]=='b'?3U:rest[0]=='o'?0U:rest[0]=='a'?254U:255U;\n", ":rest[0]=='b'?3U:rest[0]=='c'?4U:rest[0]=='f'?5U:rest[0]=='o'?0U:rest[0]=='a'?254U:255U;\n"),
    (SER, r' led green|amber|blink|off  light for 30 s; led auto, led s\n', r' led green|amber|blink|off  light for 30 s; led auto, led s; led chip|fast = blink of the microP\n'),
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


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    texts = build(undo)
    print('all places found;', len(texts), 'files would change')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in texts.items():
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
