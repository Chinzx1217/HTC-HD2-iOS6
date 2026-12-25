"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   camera: ask the clock controller, not the modem's "is on", whether the picture block is alive.
Without a word: check only. One file, IOS6LeoCamera.h, one function (cam_power) and one line each before and in cam_stream. On top of next + next2.
No new command to the modem, no new register written. Two more registers are read (0x44 and 0x280 of the clock controller, only printed)."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CAM = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoCamera.h'

EDITS = [
    (CAM, ''' *   - the modem says "on" for all three clocks and names a sensible VFE frequency, and
 *   - the clock controller shows the VFE enable bit (Linux clock-wince.c: GLBL_CLK_ENA bit 2, NS register 0x40).
 * NOT proved by this: that the block's power rail is up and its bus side not clamped. The Linux reference has modem commands
 * that switch the VFE rail (71, 72) but none that asks, never uses them on the HD2, and names no status register for it. */
''', ''' *   - the modem takes every command, says "on" for the bus clock and names a sensible VFE frequency, and
 *   - the clock controller shows the VFE enable bit (Linux clock-wince.c: GLBL_CLK_ENA bit 2), and
 *   - bit 3 of the clamp register (0x290, bit 2 there is the graphics block) is released.
 * Seen on the phone, 25 Dec: 0x290 is 8a in every reading with the camera off and 82 with these clocks on, so the modem takes
 * the clamp away together with the clock. That bit 3 is the VFE's, and that its rail comes up with it, is inferred from this.
 * The modem's "is on" (52) for VFE and MDC is 0 even then, and it is 1 for a graphics clock whose register is 0: only printed.
 * The clock source is set to internal first, as Linux does before its first access. */
'''),
    (CAM, ' uint32_t khz=0,on[3]={0,0,0},before=IOS6LeoCameraBus::clock_register(0);\n',
     ' uint32_t khz=0,on[3]={0,0,0},before=IOS6LeoCameraBus::clock_register(0),held=IOS6LeoCameraBus::clock_register(0x290),rail=IOS6LeoCameraBus::clock_register(0x280);\n'),
    (CAM, '!cam_clock(3,CAM_AXI,0))return false; /* 5 = 96 MHz */\n',
     '!cam_clock(3,CAM_AXI,0))return false; /* 5 = 96 MHz */\n if(cam_pcom(CAM_PC_VFESRC,0,0,0))return false;                      /* internal clock until the pads are reset */\n'),
    (CAM, 'if(cam_pcom(CAM_PC_IS_ON,clock[i],0,&on[i])||!on[i])known=false;\n', 'if(cam_pcom(CAM_PC_IS_ON,clock[i],0,&on[i])||(i==2U&&!on[i]))known=false;\n'),
    (CAM, ' uint32_t enable=IOS6LeoCameraBus::clock_register(0);\n', ' uint32_t enable=IOS6LeoCameraBus::clock_register(0),clamp=IOS6LeoCameraBus::clock_register(0x290);\n'),
    (CAM, '''vfe-md=%08x vfe-ns=%08x clamp=%08x\\n",(unsigned)before,(unsigned)enable,
  (unsigned)IOS6LeoCameraBus::clock_register(0x3c),(unsigned)IOS6LeoCameraBus::clock_register(0x40),(unsigned)IOS6LeoCameraBus::clock_register(0x290));
 if(enable==0xffffffffU||!(enable&4U))known=false;
 cam_say(known?"clocks confirmed; the power rail cannot be asked\\n":"NOT confirmed: picture block registers are not touched\\n");
''', '''ns40=%08x ns44=%08x clamp %08x -> %08x r280 %08x -> %08x\\n",(unsigned)before,(unsigned)enable,
  (unsigned)IOS6LeoCameraBus::clock_register(0x40),(unsigned)IOS6LeoCameraBus::clock_register(0x44),(unsigned)held,(unsigned)clamp,
  (unsigned)rail,(unsigned)IOS6LeoCameraBus::clock_register(0x280));
 if(enable==0xffffffffU||!(enable&4U)||clamp==0xffffffffU||(clamp&8U))known=false;
 cam_say(known?"clock on and clamp released\\n":"NOT confirmed: picture block registers are not touched\\n");
'''),
    (CAM, ''' if(cam_pcom(CAM_PC_VFESRC,0,0,0))return false;                      /* internal clock while the pads are reset */
 cam_say("first register access\\n");IOSleep(50);                     /* a dead block would hang here */
 uint32_t version=vfe_read(0),pad=camPad[0];                         /* only reads first */
''', ''' cam_say("first register access\\n");IOSleep(50);                     /* a dead block would hang here */
 uint32_t version=vfe_read(0);cam_say("VFE answers %08x, now the pad register\\n",(unsigned)version);IOSleep(50);
 uint32_t pad=camPad[0];                                             /* only reads first */
'''),
]


def texts(undo):
    got, bad = {}, 0
    for path, old, new in (EDITS[::-1] if undo else EDITS):
        if path not in got:
            with open(path, 'rb') as f:
                got[path] = f.read()
        t = got[path]
        end = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', end) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1:
            print('NO SINGLE MATCH', os.path.basename(path), repr(old[:70]))
            bad = 1
            continue
        got[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return got


def main(args):
    what = args[0] if args else 'check'
    if what not in ('check', 'write', 'undo', 'out'):
        sys.exit(__doc__)
    new = texts(what == 'undo')
    if what == 'out':
        os.makedirs(args[1], exist_ok=True)
        for p, t in new.items():
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    if what in ('write', 'undo'):
        lock = W + r'\out\BUILD.lock'
        if os.path.exists(lock) and (len(args) < 2 or args[1] not in open(lock, errors='replace').read()):
            sys.exit('BUILD.lock belongs to somebody else: ' + open(lock, errors='replace').read())
        for p, t in new.items():
            with open(p, 'wb') as f:
                f.write(t)
    print(what, 'OK', [os.path.basename(p) for p in new])


if __name__ == '__main__':
    main(sys.argv[1:])
