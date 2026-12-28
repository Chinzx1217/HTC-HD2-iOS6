"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   camera that ends with "did not start" (reason 5), and the accelerometer's bus faults. For B27, on top of next11 (B26).
Files in AppleARMPlatform: IOS6LeoCamera.h, IOS6LeoCameraDevice.h, leo_touch_transport.c, IOS7LeoTouchTransport.h, IOS7LeoHIDTouch.cpp. Every place exactly once, else nothing is written.
Camera: 1 the two picture buffers (832 KB) are taken when the phone starts, not at the first use, when memory in one piece can be missing. If that fails: at the use, as before, three tries.
        2 a start that fails is tried once more from the beginning. 3 a bus that is just being cleared is waited for instead of ending the start.
        4 the card says how far the start came and which sensor access failed (camera\\tools\\read_result.py). No new boot word; leo_camera=0 takes no memory.
Bus:    the accelerometer's two-byte read uses the way of leo_bus_tight=1 (last word in time); touch, compass, light, backlight and gauge keep theirs.
        Boot word leo_accel_tight=0 = as before."""
import os
import sys

N = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(N))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
CAM, DEV, HDR, BUS, HID = (A + n for n in ('IOS6LeoCamera.h', 'IOS6LeoCameraDevice.h', 'IOS7LeoTouchTransport.h', 'leo_touch_transport.c', 'IOS7LeoHIDTouch.cpp'))

EDITS = [
    (CAM, 'unsigned at,good,whole,frames,untouched,guard;bool nomemory;}camSeen;', 'unsigned at,good,whole,frames,untouched,guard;bool nomemory;uint32_t bus;}camSeen; /* bus: sensor access that failed, register<<8 | -result */'),
    (CAM, '   bool usable=touch->state.ready!=0;', '   /* no look at state.ready here: see the next line but one */'),
    (CAM, 'if(r==LEO_TOUCH_OK||r==LEO_TOUCH_ARGUMENT||!usable)return r;', 'if(r==LEO_TOUCH_OK||r==LEO_TOUCH_ARGUMENT)return r;             /* a bus that is being cleared: "not ready" for some ms */'),
    (CAM, ' if(r)cam_say("sensor write %04x failed r=%d\\n",(unsigned)reg,r);', ' if(r){camSeen.bus=reg<<8|((uint32_t)-r&255U);cam_say("sensor write %04x failed r=%d\\n",(unsigned)reg,r);}'),
    (CAM, ' if(r||r2)return false;\n if(id[0]!=0x3eU', ' if(r||r2){camSeen.bus=(r?0U:2U)<<8|((uint32_t)-(r?r:r2)&255U);return false;}\n if(id[0]!=0x3eU'),
    (CAM, 'uint32_t proofIrq,proofBad;}camLast;', 'uint32_t proofIrq,proofBad,step,stepBus;}camLast; /* step: camSeen.at, + 256 = no memory */ '),
    (CAM, ' if(!ok){m->release();return 0;}', ' if(!ok){cam_say("memory at %08x cannot be used\\n",(unsigned)first);m->release();return 0;}'),
    (CAM, ''' camTaker=t;
 if(cam_live_buffers()&&cam_map())''', ''' camTaker=t;camSeen.at=0;camSeen.bus=0;
 bool have=cam_live_buffers();for(unsigned i=0;i<2U&&!have&&!cam_quit();i++){IOSleep(150);have=cam_live_buffers();}
 camSeen.nomemory=!have;
 if(have&&cam_map())'''),
    (CAM, '(why!=CAM_END_FAULT&&why!=CAM_END_NO_PICTURE))break;', '(why!=CAM_END_FAULT&&why!=CAM_END_NO_PICTURE&&(why!=CAM_END_START||IOS6LeoCameraBus::now()-begun>2000000000ULL)))break; /* a start that failed slowly (a finger on the glass) is not repeated */'),
    (CAM, ' camLast.why=why;camLast.ms=', ' camLast.step=camSeen.at|(camSeen.nomemory?256U:0U);camLast.stepBus=camSeen.bus;\n camLast.why=why;camLast.ms='),
    (CAM, ' cam_say("use: reason=%u pictures=', ' cam_say("use: came to step %u of 4, memory %s, failed sensor access %06x\\n",(unsigned)(camLast.step&255U),camSeen.nomemory?"MISSING":"ok",(unsigned)camLast.stepBus);\n cam_say("use: reason=%u pictures='),
    (DEV, ' d->registerService();IOLog("IOS6LEO CAMERA device offered', ' if(cam_live_buffers())IOLog("IOS6LEO CAMERA buffers taken at start, %08x %08x\\n",(unsigned)camLivePa[0],(unsigned)camLivePa[1]); /* later there may be no such piece */\n d->registerService();IOLog("IOS6LEO CAMERA device offered'),
    (HDR, ' uint32_t tight;               /* boot argument leo_bus_tight */\n', ' uint32_t tight;               /* boot argument leo_bus_tight */\n uint32_t accel_tight;         /* the same only for the accelerometer, leo_accel_tight, 1 if not given */\n'),
    (HID, 'state.tight=tight==1U; /* 0 while the panel starts */', 'state.tight=tight==1U; /* 0 while the panel starts */\n  tight=1;(void)PE_parse_boot_argn("leo_accel_tight",&tight,sizeof(tight));state.accel_tight=tight==1U;'),
    (BUS, ''' r=s->gsensor_split?auxiliary_read_once(s,0x66U,cmd,data,n):sensor_read_once(s,cmd,data,n,0U);
''', ''' /* The microP holds the clock for more than 1 ms: wait_status then sleeps 2 ms, the last word comes too late and the bus hangs (got=2, gap=2990us). */
 const uint32_t was=s->tight;if(s->accel_tight&&s->io.guard)s->tight=1U;
 r=s->gsensor_split?auxiliary_read_once(s,0x66U,cmd,data,n):sensor_read_once(s,cmd,data,n,0U);
 s->tight=was;
'''),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def texts(undo):
    got, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        t = got.setdefault(path, read(path))
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and b not in a and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:80]))
            bad = 1
            continue
        got[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return got


def main(args):
    what = args[0] if args else 'check'
    if what not in ('check', 'write', 'undo', 'out') or (what == 'out' and len(args) != 2):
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
