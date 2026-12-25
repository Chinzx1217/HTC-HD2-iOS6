"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   new serial word "camera full": the last raw picture, whole (648x480, 10 bit), over the cable.
Without a word: check only. Goes on top of camera\\next (stage 2). Two files. No new access to any hardware: "camera raw" keeps a copy of what it
got anyway, "camera full" prints that copy, as often as wanted; "camera dump" forgets it. PC side: camera\\tools\\full2png.py."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CAM = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoCamera.h'
SER = W + r'\usb-serial\IOS6LeoUSBSerial.cpp'          # kbuild.ps1 copies it into the tree

EDITS = [
    (CAM, ' *   camera dump      the last raw window as 162x120 grey, hex; then forgotten\n',
     ' *   camera dump      the last raw window as 162x120 grey, hex; then forgotten\n'
     ' *   camera full      the last raw window, every bit, base64 in numbered lines; kept until "dump"\n'),
    (CAM, 'static uint8_t *camThumb;\n', 'static uint8_t *camThumb,*camKeep;static uint32_t camKeepSum;static bool camKept;\n'),
    (CAM, 'static bool cam_raw(unsigned edges,uint8_t *va,uint32_t pa)\n{\n', 'static bool cam_raw(unsigned edges,uint8_t *va,uint32_t pa)\n{\n camKept=false;\n'),
    (CAM, ''' if(!vfe_stop())return false;
 if(!cam_report(va)||frames!=3U)return false;
''', ''' if(!vfe_stop())return false;
 if(!camKeep)camKeep=(uint8_t *)IOMalloc(CAM_ROW*CAM_H);
 camKept=camKeep!=0;                                                 /* a bad picture is worth a look too */
 if(camKept){bcopy(va,camKeep,CAM_ROW*CAM_H);camKeepSum=2166136261U;for(uint32_t i=0;i<CAM_ROW*CAM_H;i++)camKeepSum=(camKeepSum^camKeep[i])*16777619U;}
 if(!cam_report(va)||frames!=3U)return false;
'''),
    (CAM, '''static void cam_dump(void)
{
''', '''/* 5760 lines "F<line> <72 bytes as base64> <check>". The console may push its own text in between or cost a letter: the
 * check tells, and a second "camera full" fills the holes. About 640 KB into a ring of 512 KB, so not faster than the cable. */
static void cam_full(void)
{
 enum{PART=72};
 static const char set[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
 if(!camKept){camEmit("no picture kept\\n");return;}
 char line[118];
 snprintf(line,sizeof(line),"CAMERA-FULL %u %u %u %u %08x\\n",(unsigned)CAM_W,(unsigned)CAM_H,(unsigned)CAM_ROW,(unsigned)PART,(unsigned)camKeepSum);camEmit(line);
 for(uint32_t n=0;n<CAM_ROW*CAM_H/PART;n++){
  const uint8_t *p=camKeep+n*PART;uint32_t a=(n&255U)+1U,b=(n>>8)+1U;
  for(unsigned i=0;i<PART;i++){a=(a+p[i])%251U;b=(b+a)%251U;}
  uint32_t at=(uint32_t)snprintf(line,sizeof(line),"F%04x ",(unsigned)n);
  for(unsigned i=0;i<PART;i+=3U){
   uint32_t v=(uint32_t)p[i]<<16|(uint32_t)p[i+1U]<<8|p[i+2U];
   line[at++]=set[v>>18];line[at++]=set[v>>12&63U];line[at++]=set[v>>6&63U];line[at++]=set[v&63U];
  }
  snprintf(line+at,sizeof(line)-at," %02x%02x\\n",(unsigned)a,(unsigned)b);camEmit(line);
  if((n&3U)==3U)IOSleep(3);                                          /* at most 150 KB/s; 5 to 15 s in all */
 }
 camEmit("CAMERA-FULL-END\\n");
}
static void cam_dump(void)
{
 if(camKeep){bzero(camKeep,CAM_ROW*CAM_H);IOFree(camKeep,CAM_ROW*CAM_H);camKeep=0;camKept=false;}
'''),
    (CAM, '/* stage 0 state, 1 id, 2 count, 3 raw, 4 dump, 5 power.', '/* stage 0 state, 1 id, 2 count, 3 raw, 4 dump, 5 power, 6 full.'),
    (CAM, ' }else if(stage==4){cam_dump();result=0;}\n', ' }else if(stage==4){cam_dump();result=0;}\n else if(stage==6){cam_full();result=0;}\n'),
    (SER, ' camera [id|power|count|raw [0-3]|dump]  camera sensor test; off again after each', ' camera [id|power|count|raw [0-3]|full|dump]  camera sensor test; off again after each'),
    (SER, 'word(rest,"power",&more)?5:-1;\n', 'word(rest,"power",&more)?5:word(rest,"full",&more)?6:-1;\n'),
    (SER, 'usage: camera [id|power|count|raw [0-3]|dump]', 'usage: camera [id|power|count|raw [0-3]|full|dump]'),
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
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr(old[:70]))
            bad = 1
            continue
        got[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return got


def main(args):
    undo = args[:1] == ['undo']
    got = texts(undo)
    print('all places found;', len(got), 'files would change')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in got.items():
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in got.items():
            with open(p, 'wb') as f:
                f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main(sys.argv[1:])
