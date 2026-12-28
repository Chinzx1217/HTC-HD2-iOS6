"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   camera: the app opens at once after every start, no test first. On top of next9, for B25.
Files: IOS6LeoCamera.h, IOS6LeoCameraDevice.h (one log text), IOS6LeoCameraTest.h, leo_camtest.h (AppleARMPlatform and bsd/kern: comments only). Every place exactly once, else nothing is written.
No boot word of its own; off as before with leo_camera=0.
The polarity is that of the passed test on the card, also of an older kernel; without a record it is CAM_PROVEN_EDGES (0, seen on this phone).
Nothing closes it after a freeze or a battery pull; the state only says what happened, until the next good use. (Until a restart it stays closed if the picture block could not be stopped.)"""
import os
import sys

N = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(N))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
CAM, DEV, TEST, REC1, REC2 = A + 'IOS6LeoCamera.h', A + 'IOS6LeoCameraDevice.h', A + 'IOS6LeoCameraTest.h', A + 'leo_camtest.h', W + r'\xnu-hd2\xnu\bsd\kern\leo_camtest.h'

BOTH = [
    ('''/* 0: the app may use the camera until the next restart. 1: a passed test counts after a restart too, until a step or the app
 * stands still. The page has HD2S_KEEP_CAMERA for its text; both have to be the same. */''', '''/* 1: the app may use the camera after every start, no test is needed. A phone that stood still or lost its power
 * with the camera on is only remembered in "stopped"; that closes nothing. 0: only after a test, until the restart. */'''),
    ('/* LEO_CAMTEST_KEEP of the kernel that wrote it: a record of a kernel with 0 opens nothing */', '/* LEO_CAMTEST_KEEP of the kernel that wrote it; not looked at any more */'),
]
EDITS = [(p, a, b) for p in (REC1, REC2) for a, b in BOTH] + [
    (CAM, ''' * A good "camera raw" also remembers E: only then may the app open the camera
 * (IOS6LeoCameraDevice.h, which runs cam_session below). So the first access to the
 * picture block after a start is always one that was typed, or tapped on the settings
 * page (IOS6LeoCameraTest.h), never the app's.
''', ''' * The app (IOS6LeoCameraDevice.h) runs cam_session below. It needs no test before it:
 * cam_session does everything itself, and E comes from the card or is CAM_PROVEN_EDGES
 * (IOS6LeoCameraTest.h). Only opening the app, or a test, starts the camera.
'''),
    (CAM, 'static int camEdges=-1; ', '''/* The one value the app takes over from the test: polarity 0. Measured on this phone on 28 Dec: "count" and "raw" passed with 0 and only
 * with 0, and the app took more than 300 pictures with it. Used when the card has no record of a passed test. */
enum{CAM_PROVEN_EDGES=0};
static int camEdges=-1; '''),
    (DEV, 'device offered; needs \\"camera id\\" and a good \\"camera raw\\" first\\n', 'device offered; the app needs no test\\n'),
    (TEST, ' if(!OSCompareAndSwap(LEO_CARD_NOT_ASKED,100,&ctCard))return;\n', ' if(!OSCompareAndSwap(LEO_CARD_NOT_ASKED,100,&ctCard)){for(unsigned i=0;ctCard==100U&&i<200U;i++)IOSleep(10);return;} /* somebody else is asking just now */\n'),
    (TEST, 'if(r.runs){r.stopped=r.runs;r.passed=0;}                         /* it began and never ended */', 'if(r.runs)r.stopped=r.runs;                                      /* it began and never ended: the page says so, the app stays open */'),
    (TEST, '''#if LEO_CAMTEST_KEEP
   if(r.passed&&r.keep&&!r.stopped&&camEdges<0){ctEdge=r.edge;camEdges=(int)r.edge;camFound=true;} /* only the permission; cam_session looks for the chip itself */
#endif
  }
 }
''', '''  }
 }
#if LEO_CAMTEST_KEEP
 if(camEdges<0){camEdges=ctRecord.passed?(int)ctRecord.edge:(int)CAM_PROVEN_EDGES;camFound=true;} /* only the permission; cam_session looks for the chip itself */
#endif
'''),
    (TEST, 'if(result==LEO_CR_FAILED)camEdges=-1;}\n', 'if(result==LEO_CR_FAILED)camEdges=LEO_CAMTEST_KEEP?(int)CAM_PROVEN_EDGES:-1;}\n'),
    (TEST, '/* The app\'s own use is written down as well: if the phone stands still in it, the next start does not open the camera again. */\n', '''/* The app's own use is written down as well: the page says after the next start that the phone stood still in it. Without the card it runs
 * all the same: nothing but opening the app starts it, so a phone that stands still cannot do so by itself at the next start. */
'''),
    (TEST, 'ctRecord.runs=LEO_CS_APP;if(ct_write())return true;ctRecord.runs=0;ctBusy=0;return false;}', 'ctRecord.runs=LEO_CS_APP;if(!ct_write())IOLog("IOS6LEO CAMERA app: the card does not know that it runs\\n");return true;}'),
    (TEST, 'static void ct_app_ended(void){ctRecord.runs=0;', 'static void ct_app_ended(void){ctRecord.runs=0;if(camLast.pictures)ctRecord.stopped=0; /* a good use */ '),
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
