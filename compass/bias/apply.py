"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   fixed error of the compass (leo_cbias) into the kernel tree. Without a word: check only.
Comes AFTER compass\\apply.py and compass\\apply_fake.py (both are in the tree since B2) and must be undone before them.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo takes exactly the added text out again.
Places are found by their text, so other changes to the same files do not matter. Changes IOS6LeoCompass.h and IOS6LeoUSBSerial.cpp.

  leo_cbias=X,Y,Z@A,B,C     boot argument: fixed error in chip axes (raw counts, about 1 uT) as read with the DAC at A,B,C
                            (without @: 0,0,0). Absent = as today
  compass bias X,Y,Z@A,B,C  the same at once, until the next start; compass bias off; compass bias = show"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
COM, SER = A + 'IOS6LeoCompass.h', A + 'IOS6LeoUSBSerial.cpp'

# (file, text that is there, text that takes its place)
EDITS = [
    (COM, ' *\n * Debug monitor: `compass read`', ''' *  leo_cbias=X,Y,Z@A,B,C  the phone's own fixed field in chip axes (raw counts),
 *                 as read with the DAC at A,B,C (without @: 0,0,0). It is taken
 *                 out of every value, and the DAC then rests at A,B,C.
 *                 Absent = nothing taken out. `compass bias` sets it live.
 *
 * Debug monitor: `compass read`'''),
    (COM, '\nclass IOS6LeoCompassService : public IOHIDEventService {\n', '''/* "X,Y,Z" or "X,Y,Z@A,B,C", then the end or a blank. 0 = not that, nothing set. */
static int leo_mag_parse_bias(const char *p,int bias[3],int home[3])
{
 int v[6]={0,0,0,0,0,0};unsigned i,digits;
 for(i=0;i<6;i++){
  bool minus=*p=='-';if(minus)p++;
  for(digits=0;*p>='0'&&*p<='9'&&digits<5U;digits++)v[i]=v[i]*10+(*p++-'0');
  if(!digits || v[i]>(i<3?2200:LEO_MAG_DAC_MAX))return 0;
  if(minus)v[i]=-v[i];
  if(i==5 || (i==2 && *p!='@'))break;
  if(*p++!=(i==2?'@':','))return 0;
 }
 if(*p && *p!=' ')return 0;
 for(i=0;i<3;i++){bias[i]=v[i];home[i]=v[i+3];}
 return 1;
}

class IOS6LeoCompassService : public IOHIDEventService {
'''),
    (COM, ' int searchStep;uint8_t searchAxes;', ' int bias[3],home[3];bool corrected; /* leo_cbias: fixed error, and the DAC it was read with */\n int searchStep;uint8_t searchAxes;'),
    (COM, ' void deliver(void);\n', ' void deliver(void);\n void goHome(void){searchStep=0;searchAfter=0;for(unsigned i=0;i<3;i++)dac[i]=base[i]=home[i];haveBase=true;rangeDirty=true;}\n'),
    (COM, ' void command(bool read,char *out,unsigned cap);\n', ' void command(bool read,char *out,unsigned cap);\n void setBias(const char *text,char *out,unsigned cap);\n'),
    (COM, ' samples=drops=errors=', ' corrected=false;for(unsigned i=0;i<3;i++)bias[i]=home[i]=0;\n samples=drops=errors='),
    (COM, ' lock=IOLockAlloc();queue=new IOS7LeoHIDQueue;\n', ''' char text[48];bzero(text,sizeof(text));
 if(PE_parse_boot_argn("leo_cbias",text,sizeof(text))){
  corrected=leo_mag_parse_bias(text,bias,home)!=0;
  if(corrected){goHome();IOLog("IOS6LEO COMPASS leo_cbias=%d,%d,%d at dac %d,%d,%d\\n",bias[0],bias[1],bias[2],home[0],home[1],home[2]);}
  else IOLog("IOS6LEO COMPASS leo_cbias is not X,Y,Z or X,Y,Z@A,B,C; not used\\n");
 }
 lock=IOLockAlloc();queue=new IOS7LeoHIDQueue;
'''),
    (COM, ' if(reset && !searchStep){searchStep=64;', ''' /* With a known fixed error the right DAC is known too: back to it, no search.
  * An axis that is at its end there still starts one. */
 if(reset && corrected)goHome();
 else if(reset && !searchStep){searchStep=64;'''),
    (COM, ' sampledAt=now;\n', ' if(rangeDirty)return; /* measured before the DAC change that is still to be written */\n sampledAt=now;\n'),
    (COM, ' for(unsigned i=0;i<3;i++)field[i]=raw[i]-(dac[i]-base[i])*LEO_MAG_STEP_UT*direction;\n',
          ' for(unsigned i=0;i<3;i++)field[i]=raw[i]-(dac[i]-base[i])*LEO_MAG_STEP_UT*direction-bias[i];\n'),
    (COM, 'extern "C" void ios6leo_compass_command(bool read,char *out,unsigned cap)\n', '''/* text = "X,Y,Z@A,B,C", "off", or empty = only show. */
void IOS6LeoCompassService::setBias(const char *text,char *out,unsigned cap)
{
 IOLockLock(lock);
 bool off=text[0]=='o'&&text[1]=='f'&&text[2]=='f',good=!*text||off;
 if(off){corrected=false;for(unsigned i=0;i<3;i++)bias[i]=0;} /* the DAC stays, values start from it */
 else if(*text && leo_mag_parse_bias(text,bias,home)){good=corrected=true;goHome();}
 if(*text && good && !halted)(void)timer->setTimeoutMS(LEO_ACCEL_SETTLE_MS);
 if(!good)snprintf(out,cap,"usage: compass bias X,Y,Z[@A,B,C] | off   (raw counts, DAC they were read with)\\n");
 else if(corrected)snprintf(out,cap,"compass bias=%d,%d,%d@%d,%d,%d\\n",bias[0],bias[1],bias[2],home[0],home[1],home[2]);
 else snprintf(out,cap,"compass bias off\\n");
 IOLockUnlock(lock);
}
extern "C" void ios6leo_compass_bias(const char *text,char *out,unsigned cap)
{
 if(compassService)compassService->setBias(text,out,cap);
 else snprintf(out,cap,"compass: not running; compass read first\\n");
}
extern "C" void ios6leo_compass_command(bool read,char *out,unsigned cap)
'''),
    (SER, 'void ios6leo_compass_command(bool read,char *out,unsigned cap);\n', 'void ios6leo_compass_command(bool read,char *out,unsigned cap);\nvoid ios6leo_compass_bias(const char *text,char *out,unsigned cap);\n'),
    (SER, '  usb_printf(" compass [read]  magnetometer x/y/z and temperature; read = sample for 30 s\\n");\n',
          '  usb_printf(" compass [read]  magnetometer x/y/z and temperature; read = sample for 30 s\\n");\n'
          '  usb_printf(" compass bias [X,Y,Z@A,B,C|off]  fixed error to take out, and the DAC it was read with\\n");\n'),
    (SER, '  char text[460];ios6leo_compass_command(*rest==\'r\',text,sizeof(text));\n', '''  char text[460];const char *more=0;
  if(word(rest,"bias",&more)){while(*more==' ')more++;ios6leo_compass_bias(more,text,sizeof(text));}
  else ios6leo_compass_command(*rest=='r',text,sizeof(text));
'''),
]


def build(undo):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        a, b = (x.encode().replace(b'\n', b'\r\n' if b'\r\n' in t else b'\n') for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr(old[:70]))
            bad = 1
            continue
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
