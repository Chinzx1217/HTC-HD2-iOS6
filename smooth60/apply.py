"""apply.py [check | write [my-lock] | undo [my-lock]]   "Smooth First" (off after a start) into the kernel tree. Without a word: check.
Goes on a tree with flicker4 and search-smooth2; undo it before them. The page and leo-wifi-dhcp are not changed here.
kern.leohd2 key 8, serial "smooth 0|1", boot argument leo_smooth60=1. Off: every call goes the old way with the old values; new are only
time stamps for each picture of mode 2 (serial "smooth"). On: see IOS6LeoSmooth.h."""
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
DIS, SW, HEAD, HEAD2 = A + r'\IOS7LeoDisplay.cpp', A + r'\IOS6LeoGLSwitch.cpp', A + r'\leo_hd2.h', X + r'\bsd\kern\leo_hd2.h'
SER, SER2 = W + r'\usb-serial\IOS6LeoUSBSerial.cpp', A + r'\IOS6LeoUSBSerial.cpp'      # kbuild.ps1 copies the first over the second
NEW = A + r'\IOS6LeoSmooth.h'
EDITS = []
for f in (HEAD, HEAD2):
    EDITS += [(f, 'enum { LEO_HD2_ALL = 0x3e };', '''enum { LEO_HD2_SMOOTH = 8 };                    /* "Smooth First", off after a start; spare[0]: the switches it pauses now, 1 << key. Their bits in on stay what was wished */
enum { LEO_HD2_ALL = 0x3e };''')]
for f in (SER, SER2):
    EDITS += [
        (f, 'int ios6leo_async_present(int on);\n', 'int ios6leo_smooth_picture(int mode);\nint ios6leo_smooth_command(const char *words,char *text,unsigned size);\n'),
        (f, 'int ios6leo_gpu_opt(int value,char *text,unsigned size);\n', 'int ios6leo_smooth_opt(int value,char *text,unsigned size);\n'),
        (f, "*mode,ios6leo_async_present(*mode-'0'));", "*mode,ios6leo_smooth_picture(*mode-'0'));"),
        (f, 'int r=ios6leo_gpu_opt(*more', 'int r=ios6leo_smooth_opt(*more'),
        (f, ' }else if(word(line,"cpu",&rest)){\n', ''' }else if(word(line,"smooth",&rest)){
  char text[420];(void)ios6leo_smooth_command(rest,text,sizeof(text));
  for(const char *p=text;*p;){char part[120];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}
 }else if(word(line,"cpu",&rest)){
'''),
    ]
EDITS += [
    (SW, 'static uint32_t up_seconds(void)', '#include "IOS6LeoSmooth.h"\nstatic uint32_t up_seconds(void)'),
    (SW, 'hd2Careful=true;hd2Note=value;return 0;}', 'hd2Careful=true;hd2Note=value;smooth_noted();return 0;}'),
    (SW, 'return ios6leo_gpu_opt(value?SPEED:0,text,sizeof(text));', 'return ios6leo_smooth_opt(value?SPEED:0,text,sizeof(text));'),
    (SW, '  return ios6leo_async_setting((int)value)?-1:0;\n', '  return smooth_picture_setting((int)value)?-1:0;\n case LEO_HD2_SMOOTH:return smooth_set(value);\n'),
    (SW, '|(picture&1U)<<LEO_HD2_PICTURE;', '|(picture&1U)<<LEO_HD2_PICTURE|(picture&1U)<<LEO_HD2_SMOOTH;'),
    (SW, '(hd2gl_try==SPEED?1U<<LEO_HD2_SPEED:0U)', '(smooth_wished_opt()==SPEED?1U<<LEO_HD2_SPEED:0U)'),
    (SW, '|(picture>>1&1U)<<LEO_HD2_PICTURE;', '|(smooth_wished_picture(picture)?1U<<LEO_HD2_PICTURE:0U)|(smoothWish?1U<<LEO_HD2_SMOOTH:0U);\n'
     ' s->spare[0]=smoothPauses?1U<<LEO_HD2_SPEED|1U<<LEO_HD2_PICTURE:0U;'),
    (SW, '7 faster picture): have', '7 faster picture 8 smooth first): have'),
    (DIS, 'static uint32_t ios7lab_abs_us(uint64_t abs)\n', '''extern "C" {volatile uint32_t ios6leo_tick_us=16667U;}   /* IOS6LeoSmooth.h: 16949, the panel's own pace, while Smooth First works */
static uint64_t partTicks[2];static uint32_t partPictures;       /* mode 2, under presentationLock: wait for a free buffer, copy */
static uint32_t ios7lab_abs_us(uint64_t abs)
'''),
    (DIS, 'extern "C" void ios6leo_fps_window(uint32_t out[4])\n', '''extern "C" int ios6leo_async_mode(void){return asyncEnabled?asyncMode:0;}
extern "C" void ios6leo_smooth_parts(uint32_t out[3])
{
    out[0]=out[1]=out[2]=0;
    if(!presentationLock)return;
    IOLockLock(presentationLock);
    out[0]=partPictures;
    for(unsigned i=0;i<2;i++){if(partPictures)out[i+1]=ios7lab_abs_us(partTicks[i]/partPictures);partTicks[i]=0;}
    partPictures=0;
    IOLockUnlock(presentationLock);
}
extern "C" void ios6leo_fps_window(uint32_t out[4])
'''),
    (DIS, '        if(asyncMode==2&&!*plain)slot=ios7lab_show3_slot();\n',
     '        if(asyncMode==2&&!*plain){const uint64_t from=mach_absolute_time();slot=ios7lab_show3_slot();partTicks[0]+=mach_absolute_time()-from;}\n'),
    (DIS, '        if(bytes&&ios6leo_ppp_stage_copy3((unsigned)slot,', '        const uint64_t from=mach_absolute_time();\n        if(bytes&&ios6leo_ppp_stage_copy3((unsigned)slot,'),
    (DIS, 'result=kIOReturnSuccess;\n        }else if(bytes){retry=true;',
     'result=kIOReturnSuccess;\n            partTicks[1]+=mach_absolute_time()-from;++partPictures;\n        }else if(bytes){retry=true;'),
    (DIS, 'clock_interval_to_absolutetime_interval(16667,NSEC_PER_USEC,&intervalTime);',
     'clock_interval_to_absolutetime_interval(ios6leo_tick_us,NSEC_PER_USEC,&intervalTime);'),
    (DIS, 'clock_interval_to_absolutetime_interval(16667, NSEC_PER_USEC, &intervalTime);',
     'clock_interval_to_absolutetime_interval(ios6leo_tick_us, NSEC_PER_USEC, &intervalTime);'),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def build(undo=False, start=None):
    text = dict(start or {})
    for f, a, b in (reversed(EDITS) if undo else EDITS):
        if f not in text:
            text[f] = read(f)
        if undo:
            a, b = b, a
        for end in (b'\r\n', b'\n'):                                  # both kinds of line ends occur
            x, y = (t.encode().replace(b'\n', end) for t in (a, b))
            if x in text[f]:
                break
        if end == b'\n' and '\n' not in a and b'\r\n' in text[f][max(0, text[f].find(x) - 200):text[f].find(x) + 200]:
            y = y.replace(b'\n', b'\r\n')
        if text[f].count(x) != 1:
            sys.exit('NOTHING WRITTEN: %d times in %s: %r' % (text[f].count(x), os.path.basename(f), a[:80]))
        text[f] = text[f].replace(x, y)
    return text


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    if (mode == 'undo') != os.path.exists(NEW):
        sys.exit('NOTHING WRITTEN: it is %s the tree' % ('not in' if mode == 'undo' else 'already in'))
    text = build(mode == 'undo')
    if any(read(f) != t for f, t in build(mode != 'undo', text).items()):
        sys.exit('NOTHING WRITTEN: the way back does not give the same bytes')
    print('%d files, all places found, the way back gives the same bytes' % len(text))
    if mode == 'check':
        return
    if sys.argv[2:] != ['my-lock'] and any(os.path.exists(W + r'\out' + n) for n in (r'\BUILD.lock', r'\BUILD2.lock')):
        sys.exit('NOTHING WRITTEN: a build lock exists')
    if mode == 'write':
        text[NEW] = read(H + r'\IOS6LeoSmooth.h')
    for f, t in text.items():
        with open(f, 'wb') as o:
            o.write(t)
    if mode == 'undo':
        os.remove(NEW)
    print('UNDONE' if mode == 'undo' else 'WRITTEN')


if __name__ == '__main__':
    main()
