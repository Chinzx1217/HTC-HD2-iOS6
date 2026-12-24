"""apply_map.py [write [my-lock] | undo [my-lock] | out DIR]   B7: axis map of the compass live, and 123 as its default. Without a word: check only.
Needs apply.py (leo_cbias, in the tree since B6). Works before or after hd2-settings\\next\\apply.py; undo in any order too.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo takes exactly the added text out again.
Changes IOS6LeoCompass.h in the tree and work\\usb-serial\\IOS6LeoUSBSerial.cpp (kbuild.ps1 copies that one into the tree).

  leo_cmap=NNN       boot argument as before; without it now 123, not 243. leo_cmap=243 = exactly as in B6
  compass map NNN    the same at once, until the next start; compass map 0 = back to the map of the start; compass map = show
  int ios6leo_compass_map(int map)   for other kernel code: map < 0 only asks, 0 = the map of the start, NNN = set.
                     Returns the map in use afterwards; -1 = no such map, or the compass does not run. Then nothing was changed."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COM = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoCompass.h'
SER = W + r'\usb-serial\IOS6LeoUSBSerial.cpp'

# (file, text that is there, text that takes its place)
EDITS = [
    (COM, ''' *                 Default 243 = HTCLEO_LAYOUTS[0] of the board file (x=Y, y=-X,
 *                 z=Z); NOT yet compared with a real compass.
''', ''' *                 Default 123: HTC's daemon turns the field by LAYOUTS[2] of the
 *                 board file (-X,-Y,Z) and the HD2's Android library then changes
 *                 the signs of x and y. LAYOUTS[0] (243, the default until B6) is
 *                 not used for these values. On the phone 243 showed 271 at north,
 *                 as it must if 123 is right; NOT yet tried with 123 itself.
 *                 `compass map NNN` sets it live, 0 = as at the start.
'''),
    (COM, ' uint8_t axisMap[3],gain[3];\n', ' uint8_t axisMap[3],startMap[3],gain[3];\n'),
    (COM, ' void command(bool read,char *out,unsigned cap);\n', ' void command(bool read,char *out,unsigned cap);\n int useMap(int map);\n'),
    (COM, ' axisMap[0]=2;axisMap[1]=4;axisMap[2]=3;', ' for(unsigned i=0;i<3;i++)axisMap[i]=startMap[i]=(uint8_t)(i+1U);\n '),
    (COM, ' char text[48];bzero(text,sizeof(text));\n', ' for(unsigned i=0;i<3;i++)startMap[i]=axisMap[i];\n char text[48];bzero(text,sizeof(text));\n'),
    (COM, 'extern "C" void ios6leo_compass_command(bool read,char *out,unsigned cap)\n', '''/* < 0 only asks, 0 = the map of the start, else three digits. -1 = refused. The fixed
 * error is in chip axes and stays right with every map. */
int IOS6LeoCompassService::useMap(int map)
{
 int now=-1;
 IOLockLock(lock);
 if(map==0)for(unsigned i=0;i<3;i++)axisMap[i]=startMap[i];
 if(map<=0 || leo_accel_parse_map((uint32_t)map,axisMap))now=axisMap[0]*100+axisMap[1]*10+axisMap[2];
 IOLockUnlock(lock);
 return now;
}
extern "C" int ios6leo_compass_map(int map){return compassService?compassService->useMap(map):-1;}
extern "C" void ios6leo_compass_command(bool read,char *out,unsigned cap)
'''),
    (SER, 'void ios6leo_compass_bias(const char *text,char *out,unsigned cap);\n', 'void ios6leo_compass_bias(const char *text,char *out,unsigned cap);\nint ios6leo_compass_map(int map);\n'),
    (SER, '  usb_printf(" compass bias [X,Y,Z@A,B,C|off]', '  usb_printf(" compass map [NNN|0]  axes for iOS x,y,z: 1-3 = chip X,Y,Z, 4-6 = the opposite; 0 = as at the start\\n");\n  usb_printf(" compass bias [X,Y,Z@A,B,C|off]'),
    (SER, '  if(word(rest,"bias",&more)){', '''  if(word(rest,"map",&more)){
   while(*more==' ')more++;
   int map=*more?0:-1;unsigned digits=0;
   while(*more>='0'&&*more<='9'&&digits<4U){map=map*10+(*more++-'0');digits++;}
   while(*more==' ')more++;
   map=*more?-1:ios6leo_compass_map(map);
   if(map>0)snprintf(text,sizeof(text),"compass map=%d\\n",map);
   else snprintf(text,sizeof(text),"compass map: not changed; three digits, each axis once, and the compass must run (compass read)\\n");
  }else if(word(rest,"bias",&more)){'''),
]


def change(texts, edits, undo):
    """texts {path: bytes}; returns False when a place is not there exactly once"""
    ok = True
    for path, old, new in reversed(edits) if undo else edits:
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr((new if undo else old)[:70]))
            ok = False
            continue
        texts[path] = t.replace(a, b)
    return ok


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    texts = {p: open(p, 'rb').read() for p in (COM, SER)}
    if not change(texts, EDITS, undo):
        sys.exit('NOTHING WRITTEN')
    print('all places found; 2 files would change')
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
