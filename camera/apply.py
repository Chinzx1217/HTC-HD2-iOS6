"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   camera bring-up test into the kernel tree. Without a word: check only.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo takes exactly the added text out again.
Places are found by their text, so other changes to the same files do not matter. Works with and without the compass."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
T, H = A + 'leo_touch_transport.c', A + 'IOS7LeoTouchTransport.h'
HID, SER = A + 'IOS7LeoHIDTouch.cpp', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
NEW, SRC = A + 'IOS6LeoCamera.h', W + r'\camera\src\IOS6LeoCamera.h'

READ = 'int leo_touch_gsensor_read(LeoTouchState *s,uint32_t cmd,uint8_t *data,uint32_t n)\n{\n'
LED = '/* Notification light, microP command 0x51 {0, mode 0..3}, same rules as above. */\n'
FRIEND = ' friend class IOS6LeoAccelService;'
ACC = 'void ios7leo_register_hid_touch(IOService *platform)\n{\n'
VIB = 'void ios6leo_vib_command(int ms,char *out,unsigned cap);\n'
HELP = '  usb_printf(" wifi            Wi-Fi state, network, RSSI\\n'
RUN = 'static void run_command(const char *line)\n{\n'
CMD = ' }else if(word(line,"vib",&rest)){\n'

# (file, text that is there, text put in front of it)
EDITS = [
    (T, READ, '''/* Camera sensor S5K3E2FX, address 0x10: 16-bit register numbers. Same gate as
 * the accelerometer. The lens motor registers 0x3130/0x3131 are refused. */
static int camera_register(uint32_t reg)
{
 uint32_t page=reg>>8;
 return page==1U||page==2U||page==3U||page==0x30U||(page==0x31U&&reg!=0x3130U&&reg!=0x3131U);
}
int leo_touch_camera_write(LeoTouchState *s,uint32_t reg,uint32_t value)
{
 int r;uint8_t data[2]={(uint8_t)reg,(uint8_t)value};
 if(!s||value>255U||!camera_register(reg))return LEO_TOUCH_ARGUMENT;
 r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;
 r=auxiliary_complete(s,0x10U,auxiliary_write_once(s,0x10U,reg>>8,data,2U));
 if(r==LEO_TOUCH_OK)bus_progress(s);
 return r;
}
int leo_touch_camera_read(LeoTouchState *s,uint32_t reg,uint8_t *data,uint32_t n)
{
 int r;uint32_t i;uint8_t low=(uint8_t)reg,result[2]={0,0};
 if(!s||!data||!((reg==0U&&n==2U)||(reg==2U&&n==1U)||(n==1U&&camera_register(reg))))return LEO_TOUCH_ARGUMENT;
 r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;
 r=auxiliary_write_once(s,0x10U,reg>>8,&low,1U);
 if(r==LEO_TOUCH_OK){
  s->transfer_start_ns=s->io.now_ns(s->io.cookie);
  r=wait_status(s,1U,BUS_ACTIVE,0U,0);if(r==LEO_TOUCH_OK)r=address_to(s,0x10U,1);
 }
 if(r==LEO_TOUCH_OK&&n==1U){r=wait_status(s,3U,RX_STATE,RX_STATE,1);if(r==LEO_TOUCH_OK)wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);}
 for(i=0;r==LEO_TOUCH_OK&&i<n;i++){
  r=wait_status(s,4U,READ_FULL,READ_FULL,1);if(r!=LEO_TOUCH_OK)break;
  if(n-i==2U)wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);
  result[i]=(uint8_t)rd(s,LEO_TOUCH_I2C,I2C_READ);
 }
 if(r==LEO_TOUCH_OK)r=wait_status(s,1U,BUS_ACTIVE,0U,0);
 r=auxiliary_complete(s,0x10U,r);
 if(r!=LEO_TOUCH_OK)return r;
 for(i=0;i<n;i++)data[i]=result[i];
 bus_progress(s);return r;
}
'''),
    (H, LED, '''/* Camera sensor 0x10, 16-bit registers, same rules as above. */
int leo_touch_camera_write(LeoTouchState *,uint32_t reg,uint32_t value);
int leo_touch_camera_read(LeoTouchState *,uint32_t reg,uint8_t *,uint32_t);
'''),
    (HID, FRIEND, ' friend class IOS6LeoCameraBus; /* IOS6LeoCamera.h */\n'),
    (HID, ACC, '#include "IOS6LeoCamera.h" /* serial command only, nothing at boot */\n'),
    (SER, VIB, 'int ios6leo_camera_run(int stage,unsigned edges,void (*emit)(const char *));\n'),
    (SER, RUN, '''static volatile UInt32 cameraBusy;static int cameraStage;static unsigned cameraEdges;
static void camera_emit(const char *line){for(const char *p=line;*p;){char part[120];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}}
static void camera_thread(void *,wait_result_t)
{
 int result=ios6leo_camera_run(cameraStage,cameraEdges,camera_emit);
 usb_printf("camera result=%d\\nhd2> ",result);cameraBusy=0;
 thread_terminate_self();
}
'''),
    (SER, HELP, '  usb_printf(" camera [id|count|raw [0-3]|dump]  camera sensor test; off again after each\\n");\n'),
    (SER, CMD, ''' }else if(word(line,"camera",&rest)){
  const char *more=0;while(*rest==' ')rest++;
  int stage=!*rest?0:word(rest,"id",&more)?1:word(rest,"count",&more)?2:word(rest,"raw",&more)?3:word(rest,"dump",&more)?4:-1;
  if(stage<0)usb_printf("usage: camera [id|count|raw [0-3]|dump]\\n");
  else if(cameraBusy)usb_printf("camera: still running\\n");
  else{thread_t t=THREAD_NULL;cameraBusy=1;cameraStage=stage;cameraEdges=stage==3?parse_number(&more)&3U:0U;
   if(kernel_thread_start_priority(camera_thread,0,31,&t)==KERN_SUCCESS){thread_deallocate(t);usb_printf("camera started\\n");}
   else{cameraBusy=0;usb_printf("camera: no thread\\n");}}
'''),
]


def build(undo):
    texts, bad = {}, 0
    for path, at, add in EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        here = t.find(at.split('\n')[0].encode())
        stop = t.find(b'\n', here)
        end = b'\r\n' if here >= 0 and t[stop - 1:stop] == b'\r' else b'\n'
        a, b = (x.encode().replace(b'\n', end) for x in (at, add))
        old, new = (b + a, a) if undo else (a, b + a)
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
    sys.exit('NOTHING WRITTEN: IOS6LeoCamera.h is ' + ('not ' if undo else 'already ') + 'in the tree')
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
