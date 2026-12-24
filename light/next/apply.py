"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   light sensor: read as HTC's Linux does (repeated START, 10 more tries), on top of
`standby` and the present tree. Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.
Places are found by their text; "NO SINGLE MATCH" names a place another patch changed, nothing is written then.
IOS6LeoLight.h is replaced only if it is exactly the known one; undo takes that one from standby\\src.

leo_als=1 read, iOS gets nothing   leo_als=2 iOS gets values too   leo_prox=1 proximity   none: nothing runs
serial: light [read|test|on|off|way 0..2], prox [read]"""
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
T, H = A + 'leo_touch_transport.c', A + 'IOS7LeoTouchTransport.h'
SER = W + r'\usb-serial\IOS6LeoUSBSerial.cpp'  # kbuild.ps1 copies it into the tree
LIGHT, LIGHT_NEW, LIGHT_OLD = A + 'IOS6LeoLight.h', HERE + r'\src\IOS6LeoLight.h', W + r'\standby\src\IOS6LeoLight.h'
LIGHT_OLD_SHA = '327cc33538e9dfccced70268c05ac3c1c34e37a6071ff83049fafde78804591a'
LOOK, LOOK_NEW = A + 'leo_light_look.h', HERE + r'\src\leo_light_look.h'

EDITS = [
    (T, '''int leo_touch_sensor_read(LeoTouchState *s,uint32_t cmd,uint8_t *data,uint32_t n)
{
 int r;
 if(!s||!data||!((cmd==0x33U&&n==2U)||(cmd==0x83U&&n==3U)))return LEO_TOUCH_ARGUMENT;
 r=sensor_gate(s,cmd==0x83U);if(r!=LEO_TOUCH_OK)return r;
 r=auxiliary_read_once(s,0x66U,cmd,data,n);
''', '''/* way 0: as i2c_read_block in board-htcleo-microp.c, one transfer of two messages:
 * START 0x66 W, command, repeated START 0x66 R, reply, STOP. The microP cannot let
 * go of the bus between the two and holds the clock until the reply is there.
 * way 1: STOP after the command, as every other read here. way 2: also 5 ms rest. */
static int sensor_read_once(LeoTouchState *s,uint32_t cmd,uint8_t *data,uint32_t n,uint32_t way)
{
 uint8_t result[3];uint32_t i;int r;
 if(way){
  r=auxiliary_write_once(s,0x66U,cmd,0,0);
  if(r==LEO_TOUCH_OK&&way==2U)r=delay(s,5000U);
  if(r==LEO_TOUCH_OK){s->transfer_start_ns=s->io.now_ns(s->io.cookie);r=wait_status(s,1U,BUS_ACTIVE,0U,0);}
 }else{
  s->transfer_start_ns=s->io.now_ns(s->io.cookie);
  r=wait_status(s,1U,BUS_ACTIVE,0U,0);
  if(r==LEO_TOUCH_OK)r=address_to(s,0x66U,0);
  if(r==LEO_TOUCH_OK)r=wait_status(s,2U,WRITE_FULL,0U,1);
  if(r==LEO_TOUCH_OK)r=write_setup(s);
  if(r==LEO_TOUCH_OK)wr(s,LEO_TOUCH_I2C,I2C_WRITE,cmd);
 }
 if(r==LEO_TOUCH_OK)r=address_to(s,0x66U,1);
 for(i=0;r==LEO_TOUCH_OK&&i<n;i++){
  r=wait_status(s,4U,READ_FULL,READ_FULL,1);if(r!=LEO_TOUCH_OK)break;
  if(n-i==2U)wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);
  result[i]=(uint8_t)rd(s,LEO_TOUCH_I2C,I2C_READ);
 }
 if(r==LEO_TOUCH_OK)r=wait_status(s,1U,BUS_ACTIVE,0U,0);
 r=auxiliary_complete(s,0x66U,r);
 if(r==LEO_TOUCH_OK)for(i=0;i<n;i++)data[i]=result[i];
 return r;
}
int leo_touch_sensor_read(LeoTouchState *s,uint32_t cmd,uint8_t *data,uint32_t n,uint32_t way)
{
 int r;
 if(!s||!data||way>2U||!(((cmd==0x33U||cmd==0x30U)&&n==2U)||(cmd==0x83U&&n==3U)))return LEO_TOUCH_ARGUMENT;
 r=sensor_gate(s,cmd==0x83U);if(r!=LEO_TOUCH_OK)return r;
 s->last_diagnostic=0;
 r=sensor_read_once(s,cmd,data,n,way);
'''),
    (H, '''/* CM3602: supply bit 1 proximity, 2 light part; read 0x33 (2 bytes) or 0x83 (3).
''', '''/* CM3602: supply bit 1 proximity, 2 light part; read 0x33 (2 bytes) or 0x83 (3),
 * 0x30 (2) = microP version. way 0 = repeated START as in Linux, 1 STOP, 2 STOP and 5 ms.
'''),
    (H, 'int leo_touch_sensor_read(LeoTouchState *,uint32_t command,uint8_t *,uint32_t);\n',
     'int leo_touch_sensor_read(LeoTouchState *,uint32_t command,uint8_t *,uint32_t,uint32_t way);\n'),
    (SER, 'void ios6leo_light_command(unsigned which,bool read,char *out,unsigned cap);\n',
     'void ios6leo_light_command(unsigned which,const char *rest,void (*emit)(const char *));\n'),
    (SER, ''' }else if(word(line,"light",&rest)||word(line,"prox",&rest)){
  while(*rest==' ')rest++;
  char text[240];ios6leo_light_command(line[0]=='p'?1:0,*rest=='r',text,sizeof(text));usb_printf("%s",text);
''', ''' }else if(word(line,"light",&rest)||word(line,"prox",&rest)){
  ios6leo_light_command(line[0]=='p'?1:0,rest,sb_emit);
'''),
    (SER, 'light [read], prox [read]  light / proximity sensor; read = sample for 30 s\\n");\n',
     'light [read|test|on|off|way N], prox [read]  sensors; read = values for 30 s, test = ways to read, on = for iOS\\n");\n'),
]


def data(path):
    with open(path, 'rb') as f:
        return f.read()


def build(undo=False):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            texts[path] = data(path)
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    if hashlib.sha256(data(LIGHT_OLD)).hexdigest() != LIGHT_OLD_SHA:
        sys.exit('NOTHING WRITTEN: standby\\src\\IOS6LeoLight.h is not the known one')
    if data(LIGHT) != data(LIGHT_NEW if undo else LIGHT_OLD):
        sys.exit('NOTHING WRITTEN: IOS6LeoLight.h in the tree is not the expected one')
    if os.path.exists(LOOK) != undo:
        sys.exit('NOTHING WRITTEN: leo_light_look.h is ' + ('not ' if undo else 'already ') + 'in the tree')
    texts = build(undo)
    texts[LIGHT] = data(LIGHT_OLD if undo else LIGHT_NEW)
    if not undo:
        texts[LOOK] = data(LOOK_NEW)
    print('all places found;', len(texts), 'files would be written')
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
        if undo:
            os.remove(LOOK)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
