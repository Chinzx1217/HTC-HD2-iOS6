"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   camera: the start of the picture block line by line as in the HD2 Linux driver.
Goes on a tree with next7. Three files: IOS6LeoCamera.h, leo_touch_transport.c (one more register may be READ), IOS6LeoUSBSerial.cpp (help text).
Nothing runs at boot. No new modem command, no clock or voltage, no new address.
1 the pads of the camera interface are reset again before every start, while the pixel clock runs (Linux msm_vfe8x.c, commands RESET and START).
  Until now they were reset only once, before the sensor ran.
2 if the block's reset is not seen with its interrupt mask at 0, once more with the bits Linux uses. The processor's own interrupt
  controller keeps that line off (leo_qsd8250_timer.c), so still no interrupt.
3 pixel clock not visible at the pin: "count" goes on with the block's OWN clock, where no register access can hang. If it counts, that is the proof.
4 "count" that sees nothing at all tries once more with the way into the block open; the size is also read at the end of a frame.
5 "raw" without a finished picture tries once more with sizes counted from 0, and says what the bus did.
6 the sensor is asked whether it runs (mode, its own picture counter 0x0005) before anything depends on it.
7 "camera set r 2" = go on although r210 bit 0 is set, as Linux does; r218 is printed too. "camera set m 1" = sizes counted from 0."""
import os
import sys

N = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(N))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
CAM, SER, BUS = A + 'IOS6LeoCamera.h', A + 'IOS6LeoUSBSerial.cpp', A + 'leo_touch_transport.c'

EDITS = [
    (BUS, '(reg==2U&&n==1U)||(n==1U&&camera_register(reg))', '((reg==2U||reg==5U)&&n==1U)||(n==1U&&camera_register(reg))'),
    (SER, '|t MS|r 0/1|s 0xREG', '|t MS|r 0/1/2|m 0/1|s 0xREG'),
    (CAM, '''camExtra;static bool camUnreset;
''', '''camExtra;static unsigned camUnreset; /* r210 bit 0: 0 = refuse, 1 = clear it for the test, 2 = go on, as Linux does */
static bool camLess;                                                /* sizes of the picture in memory counted from 0 */
static bool camMask;                                                /* the block needs its own interrupt mask to show its state; the line to the processor stays off */
static bool camCounted;                                             /* "count" has counted a good picture on the block's own clock: the pixel clock is there although the pins do not show it */
static bool camOwnClock,camThrough;                                 /* only during "count" */
'''),
    (CAM, ''',row=IOS6LeoCameraBus::clock_register(0x214);
''', ''',row=IOS6LeoCameraBus::clock_register(0x214),next=IOS6LeoCameraBus::clock_register(0x218);
'''),
    (CAM, 'r214 %08x -> %08x\\n",(unsigned)axi', 'r214 %08x -> %08x r218 %08x -> %08x\\n",(unsigned)axi'),
    (CAM, '(unsigned)row,(unsigned)IOS6LeoCameraBus::clock_register(0x214));', '''(unsigned)row,(unsigned)IOS6LeoCameraBus::clock_register(0x214),
  (unsigned)next,(unsigned)IOS6LeoCameraBus::clock_register(0x218));'''),
    (CAM, '&&(camUnreset||(PE_parse', '&&(camUnreset==1U||(PE_parse'),
    (CAM, ' if(held210&1U){known=false;cam_say("the picture block is held in reset (r210 bit 0)\\n");}', ' if((held210&1U)&&camUnreset!=2U){known=false;cam_say("the picture block is held in reset (r210 bit 0)\\n");}'),
    (CAM, '''static bool cam_stream(void)
{
''', '''/* One way through the pad register, the same steps and values as Linux msm_camio_camif_pad_reg_reset: own clock, choose the pads, reset them,
 * back to the pixel clock. Only the pad register is used in between, never the block. */
static bool cam_pads(void)
{
 if(!cam_source(false))return false;
 cam_pad(0xf8082U,2U|3U<<17);cam_pad(0,1U<<20);cam_pad(1U<<20,0);
 return camOwnClock||cam_source(true);
}
static bool cam_ask(uint32_t reg,unsigned *value)
{uint8_t v=0;int r=IOS6LeoCameraBus::move(false,reg,&v,1);*value=r?0x100U:v;return !r;} /* 100 = no answer */
/* count: may go on without a visible pixel clock, on the block's own clock */
static bool cam_stream(bool count=false)
{
 camOwnClock=false;
'''),
    (CAM, ''' if(!cam_write(0x0100,1))return false;
 IOSleep(100);if(camExtra)IOSleep(camExtra);if(!cam_pixel_clock())return false;
''', ''' if(!cam_write(0x0100,1))return false;
 unsigned first=0,then=0,mode=0,speed=0;(void)cam_ask(0x0005,&first);
 IOSleep(100);if(camExtra)IOSleep(camExtra);
 (void)cam_ask(0x0005,&then);(void)cam_ask(0x0100,&mode);(void)cam_ask(0x0307,&speed);
 cam_say("sensor says: running=%x speed=%02x picture counter %02x -> %02x\\n",mode,speed,first,then);
 if(!cam_pixel_clock()&&!camCounted){
  if(!count)return false;
  cam_say("counting on the block's own clock instead\\n");camOwnClock=true;return true;
 }
'''),
    (CAM, ''' vfe_write(0x18,0);vfe_write(0x24,0);vfe_write(0x1c,0xffffffffU);vfe_write(0x04,0x3ff);
 if(!vfe_wait(0x20,1U<<9,50)){cam_say("VFE reset not answered, irq=%08x\\n",(unsigned)vfe_read(0x20));return false;}
 vfe_write(0x18,0);vfe_write(0x1b4''', ''' cam_pad(0,1U<<20);cam_pad(1U<<20,0);                                 /* Linux: msm_camio_camif_pad_reg_reset_2 before vfe_reset */
 if(!cam_alive())return false;
 for(;;){
  vfe_write(0x24,0);vfe_write(0x1c,0xffffffffU);vfe_write(0x18,camMask?0x200U:0);vfe_write(0x04,0x3ff);
  if(vfe_wait(0x20,1U<<9,50))break;
  if(!cam_alive())return false;
  cam_say("VFE reset not answered, irq=%08x mask=%u\\n",(unsigned)vfe_read(0x20),camMask?1U:0U);
  camMask=!camMask;if(!camMask){vfe_write(0x18,0);return false;}      /* both ways tried */
 }
 vfe_write(0x18,0);vfe_write(0x1b4'''),
    (CAM, 'vfe_write(0x48,CAM_H|(CAM_ROW/8U)<<16);vfe_write(0x4c,1U|CAM_H<<4|(CAM_ROW/8U)<<16);}', 'const uint32_t less=camLess?1U:0;vfe_write(0x48,(CAM_H-less)|(CAM_ROW/8U-less)<<16);vfe_write(0x4c,1U|(CAM_H-less)<<4|(CAM_ROW/8U)<<16);}'),
    (CAM, ' vfe_write(0x1b0,1);vfe_write(0x1bc', ''' if(!cam_pads()||!cam_alive())return false;                          /* Linux: msm_camio_camif_pad_reg_reset between the settings and vfe_start */
 vfe_write(0x1b0,1);vfe_write(0x1bc'''),
    (CAM, '(edges&3U)<<1|(pa?1U<<10:0));', '(edges&3U)<<1|(pa?1U<<10:camThrough?1U<<8:0));'),
    (CAM, '''vfe_write(0x24,pa?2:0);
''', '''vfe_write(0x24,pa?2:0);
 if(camMask)vfe_write(0x18,0xc074034bU);                              /* Linux: start, end, update, reset, picture done; and the errors */
'''),
    (CAM, '''static bool cam_count(void)
{
 bool good=false;
 for(unsigned e=0;e<4U;e++){
  if(cam_quit()||!vfe_start(e,0))return false;
  IOSleep(150);if(camExtra)IOSleep(camExtra);
  if(!cam_alive()){(void)vfe_stop();return false;}
  uint32_t irq=vfe_read(0x20),size=vfe_read(0x134);cam_status(e);
  if((irq&0xaU)==0xaU&&!(irq&1U)){good=true;camSeen.good|=1U<<e;if((size&0x3fffU)==camWide&&(size>>16&0x3fffU)==camHigh)camSeen.whole|=1U<<e;}
  if(!vfe_stop())return false;
 }
 return good;
}
''', '''static bool cam_count(void)
{
 bool good=false;uint32_t any=0;camThrough=false;
 for(unsigned turn=0;turn<8U;turn++){
  const unsigned e=turn&3U;
  if(turn==4U){if(any&0x4bU)break;camThrough=true;cam_say("nothing seen: once more with the way into the block open\\n");}
  if(cam_quit()||!vfe_start(e,0)){camThrough=false;return false;}
  IOSleep(150);if(camExtra)IOSleep(camExtra);
  if(!cam_alive()){(void)vfe_stop();camThrough=false;return false;}
  uint32_t irq=vfe_read(0x20),size=vfe_read(0x134);cam_status(e);any|=irq;
  vfe_write(0x110,0);IOSleep(60);if(camExtra)IOSleep(camExtra);       /* stop at the end of a frame: now the size is that of a whole one */
  if(!cam_alive()){(void)vfe_stop();camThrough=false;return false;}
  uint32_t end=vfe_read(0x134);cam_say(" at the end of the frame: pixels=%u lines=%u\\n",(unsigned)(end&0x3fffU),(unsigned)(end>>16&0x3fffU));
  if((irq&0xaU)==0xaU&&!(irq&1U)){
   const uint32_t want=camWide|camHigh<<16;
   good=true;camSeen.good|=1U<<e;if((size&0x3fff3fffU)==want||(end&0x3fff3fffU)==want)camSeen.whole|=1U<<e;
  }
  if(!vfe_stop()){camThrough=false;return false;}
 }
 camThrough=false;
 if(good&&camOwnClock)camCounted=true;
 return good;
}
'''),
    (CAM, '''static bool cam_raw(unsigned edges,uint8_t *va,uint32_t pa)
{
 camKept=false;
 for(uint32_t i=0;i<CAM_BYTES/4U;i++)((volatile uint32_t *)va)[i]=CAM_BLANK;
 CAM_SYNC();
 if(!vfe_start(edges,pa))return false;
 unsigned frames=0;
 while(frames<3U&&vfe_wait(0x20,1U<<18|1U<<30|1U<<20,300+camExtra)){          /* the third frame has a settled exposure */
  uint32_t irq=vfe_read(0x20);if(irq&(1U<<30|1U<<20))break;
  ++frames;if(frames<3U)vfe_write(0x1c,irq);
 }
 (void)cam_alive();vfe_write(0x110,0);IOSleep(60);if(camExtra)IOSleep(camExtra);(void)cam_alive();   /* stop at the end of a frame */
 camSeen.frames=frames;cam_status(edges);cam_say("frames=%u\\n",frames);
 if(!vfe_stop())return false;
 if(!camKeep)camKeep=(uint8_t *)IOMalloc(CAM_ROW*CAM_H);
 camKept=camKeep!=0;                                                 /* a bad picture is worth a look too */
 if(camKept){bcopy(va,camKeep,CAM_ROW*CAM_H);camKeepSum=2166136261U;for(uint32_t i=0;i<CAM_ROW*CAM_H;i++)camKeepSum=(camKeepSum^camKeep[i])*16777619U;}
 if(!cam_report(va)||frames!=3U)return false;
 camEdges=(int)edges;                                                /* the app may use it from now on */
 return true;
}
''', '''static bool cam_raw(unsigned edges,uint8_t *va,uint32_t pa)
{
 camKept=false;const bool wanted=camLess;unsigned frames=0,best=~0U;bool good=false;
 for(unsigned turn=0;turn<2U;turn++){
  for(uint32_t i=0;i<CAM_BYTES/4U;i++)((volatile uint32_t *)va)[i]=CAM_BLANK;
  CAM_SYNC();
  if(cam_quit()||!vfe_start(edges,pa)){camLess=wanted;return false;}
  frames=0;uint32_t all=0;
  while(frames<3U&&vfe_wait(0x20,1U<<18|1U<<30|1U<<20,300+camExtra)){          /* the third frame has a settled exposure */
   uint32_t irq=vfe_read(0x20);all|=irq;if(irq&(1U<<30|1U<<20))break;
   ++frames;if(frames<3U)vfe_write(0x1c,irq);
  }
  (void)cam_alive();vfe_write(0x110,0);IOSleep(60);if(camExtra)IOSleep(camExtra);(void)cam_alive();   /* stop at the end of a frame */
  all|=vfe_read(0x20);
  camSeen.frames=frames;cam_status(edges);
  cam_say("frames=%u sizes from %u, buffer=%08x turn=%08x bus=%08x\\n",frames,camLess?0U:1U,(unsigned)pa,(unsigned)vfe_read(0xc4),(unsigned)vfe_read(0x10c));
  if(!vfe_stop()){camLess=wanted;return false;}
  const bool whole=cam_report(va);
  if(camSeen.untouched<best){                                         /* a bad picture is worth a look too; the fuller one of two stays */
   best=camSeen.untouched;
   if(!camKeep)camKeep=(uint8_t *)IOMalloc(CAM_ROW*CAM_H);
   camKept=camKeep!=0;
   if(camKept){bcopy(va,camKeep,CAM_ROW*CAM_H);camKeepSum=2166136261U;for(uint32_t i=0;i<CAM_ROW*CAM_H;i++)camKeepSum=(camKeepSum^camKeep[i])*16777619U;}
  }
  good=whole&&frames==3U;
  if(good||frames||camSeen.guard||(all&(1U<<30|1U<<20))||!(all&0xaU)||turn)break;
  camLess=!camLess;cam_say("lines come in but no picture is finished: once more with the other way of giving the sizes\\n");
 }
 if(!good){camLess=wanted;return false;}
 camEdges=(int)edges;                                                /* the app may use it from now on, with the sizes that worked */
 return true;
}
'''),
    (CAM, 'r reset bit 0/1, s sensor', 'r reset bit 0/1/2, m sizes from 1/0, s sensor'),
    (CAM, '&&a<=1U)camUnreset=a!=0;', '''&&a<=2U)camUnreset=a;
 else if(k=='m'&&a<=1U)camLess=a!=0;'''),
    (CAM, 'camUnreset=false;camOwns=0;}', 'camUnreset=0;camLess=false;camOwns=0;}'),
    (CAM, 't=%u r=%u sensor registers=%u\\n",ok', 't=%u r=%u m=%u sensor registers=%u\\n",ok'),
    (CAM, 'camUnreset?1U:0U,camOwns);', 'camUnreset,camLess?1U:0U,camOwns);'),
    (CAM, 'cam_stream()&&(stage==2?cam_count()', 'cam_stream(stage==2)&&(stage==2?cam_count()'),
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
