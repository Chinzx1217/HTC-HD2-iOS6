"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   camera: values that can be changed on the phone, "camera set". One kernel, many tries.
Goes on a tree with next6. Two files: IOS6LeoCamera.h, IOS6LeoUSBSerial.cpp. Nothing runs at boot; without "camera set" everything is as before.
Only in memory, gone after a restart. No clock can be raised: the sensor's speed can only go down. Any change closes the camera for the app
until "camera raw E" was good again."""
import os
import sys

N = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(N))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
CAM, SER = A + 'IOS6LeoCamera.h', A + 'IOS6LeoUSBSerial.cpp'

EDITS = [
    (CAM, '/* Who gets the pictures of cam_session.', '''/* "camera set": tries without a new kernel. Points and lines the interface expects, extra ms for every look, the reset bit, sensor registers. */
static uint32_t camWide=1296,camHigh=972,camExtra;static bool camUnreset;
static LeoCamReg camOwn[12];static unsigned camOwns;
/* Who gets the pictures of cam_session.'''),
    (CAM, '&&PE_parse_boot_argn("leo_camera_reset",&release,sizeof(release))&&release==1){', '&&(camUnreset||(PE_parse_boot_argn("leo_camera_reset",&release,sizeof(release))&&release==1))){'),
    (CAM, 'cam_say("leo_camera_reset=1: r210 now', 'cam_say("reset bit cleared for this test: r210 now'),
    (CAM, ' if(!cam_write(0x0100,1))return false;\n IOSleep(100);', ' if(!cam_table(camOwn,camOwns))return false;\n if(!cam_write(0x0100,1))return false;\n IOSleep(100);if(camExtra)IOSleep(camExtra);'),
    (CAM, 'x=pa?(1296U-CAM_W)/2U:0,y=pa?(972U-CAM_H)/2U:0,w=pa?CAM_W:1296U,h=pa?CAM_H:972U;', 'x=pa?(camWide-CAM_W)/2U&~1U:0,y=pa?(camHigh-CAM_H)/2U&~1U:0,w=pa?CAM_W:camWide,h=pa?CAM_H:camHigh;'),
    (CAM, 'vfe_write(0x11c,1296U|972U<<16);', 'vfe_write(0x11c,camWide|camHigh<<16);'),
    (CAM, '  IOSleep(150);\n', '  IOSleep(150);if(camExtra)IOSleep(camExtra);\n'),
    (CAM, '(size&0x3fffU)==1296U&&(size>>16&0x3fffU)==972U', '(size&0x3fffU)==camWide&&(size>>16&0x3fffU)==camHigh'),
    (CAM, 'vfe_wait(0x20,1U<<18|1U<<30|1U<<20,300)', 'vfe_wait(0x20,1U<<18|1U<<30|1U<<20,300+camExtra)'),
    (CAM, '(void)cam_alive();vfe_write(0x110,0);IOSleep(60);(void)cam_alive();', '(void)cam_alive();vfe_write(0x110,0);IOSleep(60);if(camExtra)IOSleep(camExtra);(void)cam_alive();'),
    (CAM, '/* stage 0 state, 1 id,', '''/* what = letter<<24 | a<<8 | b. Letters: w points, h lines, t extra ms, r reset bit 0/1, s sensor register a = b, c clear, 0 only show. */
static bool cam_set(unsigned what)
{
 const unsigned k=what>>24,a=what>>8&0xffffU,b=what&255U;bool ok=true;
 if(k=='w'&&a>=CAM_W&&a<=2608U&&!(a&1U))camWide=a;
 else if(k=='h'&&a>=CAM_H&&a<=1960U)camHigh=a;
 else if(k=='t'&&a<=500U)camExtra=a;
 else if(k=='r'&&a<=1U)camUnreset=a!=0;
 else if(k=='c'){camWide=1296;camHigh=972;camExtra=0;camUnreset=false;camOwns=0;}
 else if(k=='s'){
  /* turning, format, exposure, size, steps; 0307 = speed, only downwards */
  ok=(a==0x0101U&&b<4U)||a==0x0112U||a==0x0113U||(a>=0x0202U&&a<=0x0205U)||(a>=0x0340U&&a<=0x034fU)||(a>=0x0381U&&a<=0x0387U)||
   (a==0x0307U&&b>=0x40U&&b<=(camVersion==4U?0x83U:0xa6U)&&camFound);
  unsigned i=0;while(i<camOwns&&camOwn[i].reg!=a)i++;
  if(i>=sizeof(camOwn)/sizeof(camOwn[0]))ok=false;
  if(ok){camOwn[i].reg=(uint16_t)a;camOwn[i].value=(uint8_t)b;if(i==camOwns)camOwns++;}
 }else if(k)ok=false;
 if(k&&ok)camEdges=-1;                                              /* the app waits for a new good "raw" */
 cam_say("set%s: w=%u h=%u t=%u r=%u sensor registers=%u\\n",ok?"":" REFUSED",(unsigned)camWide,(unsigned)camHigh,(unsigned)camExtra,camUnreset?1U:0U,camOwns);
 for(unsigned i=0;i<camOwns;i++)cam_say(" s 0x%04x 0x%02x\\n",(unsigned)camOwn[i].reg,(unsigned)camOwn[i].value);
 return ok;
}
/* stage 7 set (edges = what cam_set takes), 0 state, 1 id,'''),
    (CAM, ' }else if(stage==4){cam_dump();result=0;}\n', ' }else if(stage==4){cam_dump();result=0;}\n else if(stage==7)result=cam_set(edges)?0:-3;\n'),
    (SER, 'word(rest,"full",&more)?6:-1;', 'word(rest,"full",&more)?6:word(rest,"set",&more)?7:-1;\n  unsigned what=0;if(stage==7){while(*more==\' \')more++;if(*more){what=(unsigned)(uint8_t)*more<<24;while(*more&&*more!=\' \')more++;unsigned a=parse_number(&more),b=parse_number(&more);what=a>0xffffU||b>255U?0xff000000U:what|a<<8|b;}}'),
    (SER, 'cameraEdges=stage==3?parse_number(&more)&3U:0U;', 'cameraEdges=stage==7?what:stage==3?parse_number(&more)&3U:0U;'),
    (SER, 'usage: camera [id|power|count|raw [0-3]|full|dump]\\n', 'usage: camera [id|power|count|raw [0-3]|full|dump|set [w N|h N|t MS|r 0/1|s 0xREG 0xVAL|clear]]\\n'),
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
