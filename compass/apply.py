"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   compass (leo_compass=1) into the kernel tree. Without a word: check only.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo takes exactly the added text out again.
Places are found by their text, so other changes to the same files do not matter."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
T, H = A + 'leo_touch_transport.c', A + 'IOS7LeoTouchTransport.h'
HID, SER, MIB = A + 'IOS7LeoHIDTouch.cpp', W + r'\usb-serial\IOS6LeoUSBSerial.cpp', X + r'\bsd\kern\kern_mib.c'
NEW, SRC = A + 'IOS6LeoCompass.h', W + r'\compass\src\IOS6LeoCompass.h'

BANK = ' else if(pin==108U){*region=LEO_TOUCH_GPIO1;*out=0x810U;*oe=0x830U;*in=0x860U;*bit=1U<<4;}\n'
ACC = '#include "IOS6LeoAccel.h"\n'
FRIEND = ' friend class IOS6LeoAccelService;'
REG = ' ios6leo_register_accel(platform);'
VIB = 'void ios6leo_vib_command(int ms,char *out,unsigned cap);\n'
HELP = '  usb_printf(" wifi            Wi-Fi state, network, RSSI\\n'
CMD = ' }else if(word(line,"vib",&rest)){\n'
MIBAT = '\t\t\t/* VirtualAudio in mediaserverd has no sound route for an\n'
LED = '/* Notification light, microP command 0x51 {0, mode 0..3}, same rules as above. */\n'
READ = 'int leo_touch_gsensor_read(LeoTouchState *s,uint32_t cmd,uint8_t *data,uint32_t n)\n{\n'

# (file, text that is there, text put in front of it, or behind it)
EDITS = [
    (T, BANK, 'after', ' else if(pin==107U){*region=LEO_TOUCH_GPIO1;*out=0x810U;*oe=0x830U;*in=0x860U;*bit=1U<<3;}\n'),
    (T, READ, 'before', '''/* AKM8973 magnetometer, address 0x1C, and its reset line GPIO107. Same gate as
 * the accelerometer: one attempt, no sleep, no traffic near a touch. */
int leo_touch_compass_reset(LeoTouchState *s,uint32_t high)
{
 int r;
 if(!s||high>1U)return LEO_TOUCH_ARGUMENT;
 r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;
 return gpio_write(s,107U,(int)high,1);
}
int leo_touch_compass_write(LeoTouchState *s,uint32_t reg,const uint8_t *data,uint32_t n)
{
 int r;
 if(!s||!data||!((reg==0xe0U&&n==1U&&(data[0]==0U||data[0]==2U||data[0]==3U))||
   ((reg==0xe1U||reg==0xe4U)&&n==3U)))return LEO_TOUCH_ARGUMENT;
 r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;
 r=auxiliary_complete(s,0x1cU,auxiliary_write_once(s,0x1cU,reg,data,n));
 if(r==LEO_TOUCH_OK)bus_progress(s);
 return r;
}
int leo_touch_compass_read(LeoTouchState *s,uint32_t reg,uint8_t *data,uint32_t n)
{
 int r;
 if(!s||!data||!((reg==0xc0U&&n==5U)||(reg==0x66U&&n==3U)))return LEO_TOUCH_ARGUMENT;
 r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;
 r=auxiliary_read_once(s,0x1cU,reg,data,n);
 if(r==LEO_TOUCH_OK)bus_progress(s);
 return r;
}
'''),
    (H, LED, 'before', '''/* AKM8973 magnetometer 0x1C, same rules as above; reset drives GPIO107. */
int leo_touch_compass_reset(LeoTouchState *,uint32_t high);
int leo_touch_compass_write(LeoTouchState *,uint32_t reg,const uint8_t *,uint32_t);
int leo_touch_compass_read(LeoTouchState *,uint32_t reg,uint8_t *,uint32_t);
'''),
    (HID, FRIEND, 'before', ' friend class IOS6LeoCompassService; /* IOS6LeoCompass.h */\n'),
    (HID, ACC, 'after', '#include "IOS6LeoCompass.h"\n'),
    (HID, REG, 'before', ' ios6leo_register_compass(platform); /* Only with leo_compass=1. */\n'),
    (SER, VIB, 'before', 'void ios6leo_compass_command(bool read,char *out,unsigned cap);\n'),
    (SER, HELP, 'before', '  usb_printf(" compass [read]  magnetometer x/y/z and temperature; read = sample for 30 s\\n");\n'),
    (SER, CMD, 'before', ''' }else if(word(line,"compass",&rest)){
  while(*rest==' ')rest++;
  char text[460];ios6leo_compass_command(*rest=='r',text,sizeof(text));
  for(const char *p=text;*p;){char part[120];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}
'''),
    (MIB, MIBAT, 'before', '''\t\t\t/* CoreLocation offers a heading only on board names it knows:
\t\t\t * locationd reads the sensor, the app itself asks
\t\t\t * headingAvailable. Only with leo_compass=1. */
\t\t\textern volatile int ios6leo_compass_published;
\t\t\tif (ios6leo_compass_published && req->p &&
\t\t\t    (!strcmp(req->p->p_comm, "locationd") ||
\t\t\t     !strcmp(req->p->p_comm, "Compass") ||
\t\t\t     !strcmp(req->p->p_comm, "Maps")))
\t\t\t\tstrlcpy(dummy, "N88AP", sizeof(dummy));
'''),
]


def build(undo):
    texts, bad = {}, 0
    for path, at, where, add in EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        here = t.find(at.split('\n')[0].encode())
        end = b'\r\n' if here >= 0 and t[t.find(b'\n', here) - 1:t.find(b'\n', here)] == b'\r' else b'\n'
        a, b = (x.encode().replace(b'\n', end) for x in (at, add))
        both = a + b if where == 'after' else b + a
        old, new = (both, a) if undo else (a, both)
        if t.count(old) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr(at[:60]))
            bad = 1
            continue
        texts[path] = t.replace(old, new)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


args = sys.argv[1:]
undo = args[:1] == ['undo']
if undo and not os.path.exists(NEW) or not undo and os.path.exists(NEW):
    sys.exit('NOTHING WRITTEN: IOS6LeoCompass.h is ' + ('not ' if undo else 'already ') + 'in the tree')
texts = build(undo)
print('all places found;', len(texts) + 1, 'files would change')
if args[:1] == ['out']:
    os.makedirs(args[1], exist_ok=True)
    for p, t in list(texts.items()) + [(NEW, open(SRC, 'rb').read())]:
        with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
            f.write(t)
elif args[:1] == ['write'] or undo:
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for p, t in texts.items():
        with open(p, 'wb') as f:
            f.write(t)
    if undo:
        os.remove(NEW)
    else:
        with open(NEW, 'wb') as f:
            f.write(open(SRC, 'rb').read())
    print('UNDONE' if undo else 'WRITTEN')
