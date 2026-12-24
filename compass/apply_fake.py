"""apply_fake.py [write [my-lock] | undo [my-lock] | out DIR]   made-up motion for the emulator into the kernel tree, after apply.py.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.
  leo_mfake=1|2  (default 0 = off) replaces the magnetometer; no bus traffic. 40 s of figure-8 movement, then heading 0, 30, 60 ...
                 15 s each. 1 = phone flat, 2 = tilted up 45 degrees. A fixed error of 25,-18,12 uT is added (what calibration must remove).
  leo_gfake=8    the accelerometer that belongs to it (needs leo_accel=1; its own bus traffic stays real)
IOS6LeoAccel.h is changed in the tree only, so accel\\tools\\patch_accel.py --undo needs this undone first."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
ACC, COM = A + 'IOS6LeoAccel.h', A + 'IOS6LeoCompass.h'

MOTION = r'''/* Test only (leo_gfake=8, leo_mfake=1|2): one made-up movement for both sensors.
 * Heading a = where the top edge points, tilt t = top edge raised. iOS axes. */
static uint32_t leoFakeTilt;static uint64_t leoFakeStart;static int leoFakeHeading=-1;
static int32_t leo_fake_sin(int32_t d) /* degrees to 1024ths, integer only */
{
 int32_t sign=1,p;
 d%=360;if(d<0)d+=360;
 if(d>=180){d-=180;sign=-1;}
 p=d*(180-d);
 return sign*((4*1024*p+(40500-p)/2)/(40500-p));
}
static void leo_fake_motion(uint64_t now,int32_t accel[3],int32_t mag[3])
{
 int32_t a,t=leoFakeTilt==2U?45:0,sa,ca,st,ct;
 if(!leoFakeStart)leoFakeStart=now;
 uint32_t ms=(uint32_t)((now-leoFakeStart)/LEO_ACCEL_MS);
 if(ms<40000U){a=(int32_t)(ms/20U);t=(int32_t)(ms/47U);leoFakeHeading=-1;}
 else a=leoFakeHeading=(int32_t)((ms-40000U)/15000U%12U)*30;
 sa=leo_fake_sin(a);ca=leo_fake_sin(a+90);st=leo_fake_sin(t);ct=leo_fake_sin(t+90);
 accel[0]=0;accel[1]=-st/4;accel[2]=-ct/4;
 /* 30 uT to the north, 25 uT down, and the fixed error of the phone */
 mag[0]=-30*sa/1024+25;
 mag[1]=(30*ct/16*ca/64-25*st)/1024-18;
 mag[2]=(-30*st/16*ca/64-25*ct)/1024+12;
}

'''
EDITS = [
    (ACC, '\nclass IOS6LeoAccelService : public IOHIDEventService {\n', '\n' + MOTION + 'class IOS6LeoAccelService : public IOHIDEventService {\n'),
    (ACC, 'sizeof(value)) && value<=7U)fake=value;', 'sizeof(value)) && value<=8U)fake=value;'),
    (ACC, '  leo_accel_fake(which,v);\n', '  if(which==8U){int32_t unused[3];leo_fake_motion(nowNanoseconds(0),v,unused);}\n  leo_accel_fake(which,v);\n'),
    (COM, ' *                 z=Z); NOT yet compared with a real compass.\n',
          ' *                 z=Z); NOT yet compared with a real compass.\n *  leo_mfake=1|2  test only: made-up field, no bus traffic (IOS6LeoAccel.h).\n'),
    (COM, ' IOHIDEventService *touch=leoAuxBusOwner;uint8_t b[5]={0,0,0,0,0};int r=LEO_TOUCH_ARGUMENT;unsigned i;\n *ready=true;\n',
          ' IOHIDEventService *touch=leoAuxBusOwner;uint8_t b[5]={0,0,0,0,0};int r=LEO_TOUCH_ARGUMENT;unsigned i;\n *ready=true;\n'
          ' if(leoFakeTilt){*usable=true;rangeDirty=false;return LEO_TOUCH_OK;}\n'),
    (COM, ' sampledAt=now;\n if(searching(now))return;\n', ' sampledAt=now;\n if(!leoFakeTilt && searching(now))return;\n'),
    (COM, ' leo_accel_map(axisMap,field,v);\n',
          ' leo_accel_map(axisMap,field,v);\n if(leoFakeTilt){int32_t unused[3];int before=leoFakeHeading;leo_fake_motion(now,unused,v);\n'
          '  if(before!=leoFakeHeading)IOLog("IOS6LEO COMPASS made-up heading %d\\n",leoFakeHeading);}\n'),
    (COM, ' if(!leoAuxBusOwner){IOLog("IOS6LEO COMPASS no touch bus owner; not published\\n");return;}\n',
          ' if(!leoAuxBusOwner){IOLog("IOS6LEO COMPASS no touch bus owner; not published\\n");return;}\n'
          ' {uint32_t fake=0;if(PE_parse_boot_argn("leo_mfake",&fake,sizeof(fake)) && fake<=2U)leoFakeTilt=fake;}\n'),
]


def build(undo):
    texts, bad = {}, 0
    for path, old, new in EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        a, b = (x.encode().replace(b'\n', b'\r\n' if b'\r\n' in t else b'\n') for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr(old[:60]))
            bad = 1
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


args = sys.argv[1:]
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