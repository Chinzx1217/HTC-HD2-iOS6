"""apply.py [write [my-lock] | undo [my-lock]]   serial command `fine`: two questions to lamp chip and panel hardware. No argument = only look.

Changes nothing by itself. `fine` only reads; `fine lamp`, `fine gain N`, `fine fade` need the boot argument leo_fine=1.
Works on the tree with or without light\\smooth\\apply.py."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
P = X + r'\pexpert\arm' + '\\'
PE, T, SER = P + 'pe_qsd8250_leo.c', A + 'IOS7LeoHIDTouch.cpp', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
NEW = {P + 'leo_panel_gain.h': HERE + r'\leo_panel_gain.h', A + 'IOS6LeoFine.h': HERE + r'\IOS6LeoFine.h'}

EDITS = [
    (PE, '#include "leo_show3_panel.h"\n', '#include "leo_show3_panel.h"\n#include "leo_panel_gain.h"\n'),
    (T, ' int setHardwareLed(unsigned);\n', ' int setHardwareLed(unsigned);\n int setHardwareLampByte(uint8_t);\n'),
    (T, 'int IOHIDEventService::setHardwareLed(unsigned mode)\n',
     '''/* `fine lamp`: the bare byte of the lamp's level. Never switches the lamp on or off. */
int IOHIDEventService::setHardwareLampByte(uint8_t value)
{
 if(buttons || value>0x9fU)return LEO_TOUCH_ARGUMENT;
 IOLockLock(lock);int r=micropWrite(this,0x22,&value,1);publishSnapshot();IOLockUnlock(lock);return r;
}
int IOHIDEventService::setHardwareLed(unsigned mode)
'''),
    (T, 'extern "C" int ios6leo_hardware_led(unsigned mode)\n',
     '''extern "C" int ios6leo_hardware_lamp_byte(uint8_t value)
{return leoAuxBusOwner?leoAuxBusOwner->setHardwareLampByte(value):LEO_TOUCH_NOT_READY;}
extern "C" int ios6leo_hardware_led(unsigned mode)
'''),
    (SER, 'static void run_command(const char *line)\n',
     '#include "IOS6LeoPowerObservation.h"\n#include "IOS6LeoBacklightProtocol.h"\n#include "IOS6LeoFine.h"\nstatic void run_command(const char *line)\n'),
    (SER, ' }else if(word(line,"camera",&rest)){\n', ' }else if(word(line,"fine",&rest)){\n  fine_command(rest);\n }else if(word(line,"camera",&rest)){\n'),
]


def data(path):
    with open(path, 'rb') as f:
        return f.read()


def build(undo=False, start=None):
    texts, bad = dict(start or {}), 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            texts[path] = data(path)
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1:
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:90]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo']) or args[1:] not in ([], ['my-lock']):
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    for p, source in NEW.items():
        if os.path.exists(p) != undo or undo and data(p) != data(source):
            sys.exit('NOTHING WRITTEN: %s in the tree is not as expected' % os.path.basename(p))
    texts = build(undo)
    print('all places found;', len(texts), 'files to change and', len(NEW), 'new ones')
    if not args:
        return
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    if not undo:
        texts.update((p, data(s)) for p, s in NEW.items())
    for p, t in texts.items():
        with open(p, 'wb') as f:
            f.write(t)
    if undo:
        for p in NEW:
            os.remove(p)
    print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
