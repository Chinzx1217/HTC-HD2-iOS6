"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   camera: what could still make "camera count" stand still, and an end for every wait.
Goes on a tree with next5. Two files: IOS6LeoCamera.h, IOS6LeoCameraTest.h. Nothing runs at boot. No new modem command, no clock or voltage raised.
1 the reset register of the picture block (clock controller 0x210, bit 0; Linux msm_io8x.c) is read before the first access; still held = refused.
  Only with the boot argument leo_camera_reset=1 (default: not there) that one bit is cleared for the time of the test and put back.
2 the block runs on the sensor's pixel clock only while that clock is seen at the pin; if it goes away, the block gets its own clock back first.
  If the modem does not do that, no register of the block is touched any more until the restart.
3 before the sensor is stopped the block gets its own clock back.
4 a step has 20 s in all (a finger on the glass could stretch it to minutes); a dead modem is not asked 20 times.
5 the page's test takes the next polarity when it is repeated after a bad picture."""
import os
import sys

N = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(N))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
CAM, TEST = A + 'IOS6LeoCamera.h', A + 'IOS6LeoCameraTest.h'

EDITS = [
    (CAM, 'static bool camFound,camStuck;static uint32_t camVersion;', '''static bool camExternal,camClockSeen,camDead;                       /* the block runs on the pixel clock; that clock can be seen at the pin; never touch the block again */
static uint32_t camHeld;                                            /* reset bit that we have cleared, to be put back */
static bool camFound,camStuck;static uint32_t camVersion;'''),
    (CAM, ''' static uint32_t pin_levels(void){''', ''' /* one bit of the reset register, only with leo_camera_reset=1; everybody else's bits stay as they are at this moment */
 static void reset_bit(uint32_t bit,bool held)
 {
  IOHIDEventService *t=leoAuxBusOwner;boolean_t irq=ml_set_interrupts_enabled(FALSE);
  uint32_t v=t->readRegister(t,LEO_TOUCH_CLOCK,0x210);t->writeRegister(t,LEO_TOUCH_CLOCK,0x210,held?v|bit:v&~bit);
  ml_set_interrupts_enabled(irq);
 }
 static uint32_t pin_levels(void){'''),
    (CAM, '''/* Only while cam_session runs: closed, forgotten, screen off, or the start takes too long. */
static bool cam_quit(void)
{return camTaker&&((camStartLimit&&IOS6LeoCameraBus::now()>camStartLimit)||camTaker->quit(camTaker->who)!=0U);}
''', '''/* The time is up, or whoever takes the pictures is gone: closed, forgotten, screen off. */
static bool cam_quit(void)
{return (camStartLimit&&IOS6LeoCameraBus::now()>camStartLimit)||(camTaker&&camTaker->quit(camTaker->who)!=0U);}
'''),
    (CAM, ''' int bad=0;
 for(uint32_t pin=0;pin<16U;pin++){                                 /* func, output, pull, strength */
''', ''' int bad=0,silent=0;
 for(uint32_t pin=0;pin<16U&&silent<2;pin++){                       /* func, output, pull, strength */
'''),
    (CAM, '  if(cam_pcom(CAM_PC_PIN,pin<<4|cfg,0,0)){++bad;if(on)break;}\n',
     '  int r=cam_pcom(CAM_PC_PIN,pin<<4|cfg,0,0);\n  if(r){++bad;if(r!=-4)++silent;if(on)break;}                       /* -4 = answered with no; anything else: the modem is not there */\n'),
    (CAM, '''static void cam_off(void)
{
 static const uint8_t clock[4]={CAM_MCLK,CAM_VFE,CAM_MDC,CAM_AXI};
''', '''/* Who drives the picture block: false = its own clock, true = the sensor's pixel clock. */
static bool cam_source(bool external)
{
 if(cam_pcom(CAM_PC_VFESRC,external?1U:0U,0,0)){
  if(camExternal){camDead=true;cam_say("the block did not get its own clock back: not touched again before a restart\\n");}
  return false;
 }
 camExternal=external;IOSleep(10);return true;
}
static void cam_off(void)
{
 static const uint8_t clock[4]={CAM_MCLK,CAM_VFE,CAM_MDC,CAM_AXI};
 if(camExternal&&!camStuck&&!camDead)(void)cam_source(false);        /* while the pixel clock still runs */
 if(camHeld&&!camStuck){IOS6LeoCameraBus::reset_bit(camHeld,true);camHeld=0;}
'''),
    (CAM, '''static uint32_t vfe_read(uint32_t reg){uint32_t v=camVfe[reg/4];CAM_SYNC();return v;}
static void vfe_write(uint32_t reg,uint32_t v){camVfe[reg/4]=v;CAM_SYNC();}
''', '''/* Is there a clock for a register access? Without one the access never ends and the processor stands. The pixel clock is looked for
 * at the pin (it is found within some reads; 6 ms at most). Gone: the block gets its own clock back, and only then it is reachable. */
static bool cam_alive(void)
{
 if(camDead)return false;
 if(!camExternal||!camClockSeen)return true;
 for(unsigned round=0;round<6U;round++){
  uint32_t high=0,low=0;
  for(unsigned i=0;i<200U;i++){uint32_t v=IOS6LeoCameraBus::pin_levels();high|=v;low|=~v;if(high&low&0x1000U)return true;}
  IOSleep(1);
 }
 cam_say("the pixel clock is gone\\n");(void)cam_source(false);return false;
}
static uint32_t vfe_read(uint32_t reg){if(camDead)return 0;uint32_t v=camVfe[reg/4];CAM_SYNC();return v;}
static void vfe_write(uint32_t reg,uint32_t v){if(camDead)return;camVfe[reg/4]=v;CAM_SYNC();}
'''),
    (CAM, ' *   - bit 3 of the clamp register (0x290, bit 2 there is the graphics block) is released.\n',
     ''' *   - bit 3 of the clamp register (0x290, bit 2 there is the graphics block) is released, and
 *   - bit 0 of the reset register (0x210, Linux msm_io8x.c msm_camio_vfe_blk_reset) is not set: a block held in reset does not answer.
'''),
    (CAM, ',rail=IOS6LeoCameraBus::clock_register(0x280);\n', ''',rail=IOS6LeoCameraBus::clock_register(0x280);
 const uint32_t axi=IOS6LeoCameraBus::clock_register(0x208),apps=IOS6LeoCameraBus::clock_register(0x210),row=IOS6LeoCameraBus::clock_register(0x214);
'''),
    (CAM, ' if(cam_pcom(CAM_PC_VFESRC,0,0,0))return false;                      /* internal clock until the pads are reset */\n IOSleep(10);\n',
     ' if(!cam_source(false))return false;                                 /* its own clock until the pads are reset */\n'),
    (CAM, ' cam_say(known?"clock on and clamp released\\n"', ''' uint32_t held210=IOS6LeoCameraBus::clock_register(0x210);int release=0;
 cam_say("resets: r208 %08x -> %08x r210 %08x -> %08x r214 %08x -> %08x\\n",(unsigned)axi,(unsigned)IOS6LeoCameraBus::clock_register(0x208),
  (unsigned)apps,(unsigned)held210,(unsigned)row,(unsigned)IOS6LeoCameraBus::clock_register(0x214));
 if(known&&(held210&1U)&&held210!=0xffffffffU&&PE_parse_boot_argn("leo_camera_reset",&release,sizeof(release))&&release==1){
  camHeld=1U;IOS6LeoCameraBus::reset_bit(1U,false);IOSleep(10);held210=IOS6LeoCameraBus::clock_register(0x210);
  cam_say("leo_camera_reset=1: r210 now %08x\\n",(unsigned)held210);
 }
 if(held210&1U){known=false;cam_say("the picture block is held in reset (r210 bit 0)\\n");}
 cam_say(known?"clock on and clamp released\\n"'''),
    (CAM, ''' * the pins first: 12 pixel clock, 13 line, 14 frame, 15 our own 24 MHz (input register 0x850 = pins 0..15). If not even
 * our own clock can be seen this way, the look says nothing and only a line is printed. */
''', ''' * the pins first: 12 pixel clock, 13 line, 14 frame, 15 our own 24 MHz (input register 0x850 = pins 0..15). Without the pixel
 * clock only lines or frames that move count as a proof, and only if our own clock cannot be seen this way either. Nothing seen = no. */
'''),
    (CAM, ' if((moved&0x8000U)&&!(moved&0x1000U)){cam_say("no pixel clock: picture block is left alone\\n");return false;}\n return true;\n',
     ' camClockSeen=(moved&0x1000U)!=0;\n if(!camClockSeen&&((moved&0x8000U)||!(moved&0x6000U))){cam_say("no pixel clock: picture block is left alone\\n");return false;}\n return true;\n'),
    (CAM, ' if(cam_pcom(CAM_PC_VFESRC,1,0,0))return false;\n IOSleep(10);\n if(!cam_write(0x0103,1))return false;\n',
     ' if(!cam_write(0x0103,1))return false;\n'),
    (CAM, ' IOSleep(100);if(!cam_pixel_clock())return false;\n',
     ' IOSleep(100);if(!cam_pixel_clock())return false;\n if(!cam_source(true))return false;                                 /* only now: a clock is there to change to */\n'),
    (CAM, '{for(;;){if(vfe_read(reg)&bit)return true;if(!ms--)return false;IOSleep(1);}}\n',
     '{for(;;){if(!cam_alive())return false;if(vfe_read(reg)&bit)return true;if(!ms--)return false;IOSleep(1);}}\n'),
    (CAM, ' if(!pong)pong=pa;\n', ' if(!pong)pong=pa;\n if(!cam_alive())return false;\n'),
    (CAM, ' vfe_write(0x18,0);vfe_write(0x110,2);vfe_write(0x0c,0);vfe_write(0x104,1);\n bool halted=vfe_wait(0x10c,1U<<5,200);\n',
     ' (void)cam_alive();vfe_write(0x18,0);vfe_write(0x110,2);vfe_write(0x0c,0);vfe_write(0x104,1);\n'
     ' bool halted=vfe_wait(0x10c,1U<<5,200)||(cam_alive()&&vfe_wait(0x10c,1U<<5,200)); /* the second: the pixel clock went away in between */\n'),
    (CAM, '  IOSleep(150);\n  uint32_t irq=vfe_read(0x20),size=', '  IOSleep(150);\n  if(!cam_alive()){(void)vfe_stop();return false;}\n  uint32_t irq=vfe_read(0x20),size='),
    (CAM, ' vfe_write(0x110,0);IOSleep(60);                                     /* stop at the end of a frame */\n',
     ' (void)cam_alive();vfe_write(0x110,0);IOSleep(60);(void)cam_alive();   /* stop at the end of a frame */\n'),
    (CAM, '  unsigned why=t->quit(t->who);if(why)return why;\n', '  unsigned why=t->quit(t->who);if(why)return why;\n  if(!cam_alive())return CAM_END_NO_PICTURE;\n'),
    (CAM, '   vfe_write(0x110,0);IOSleep(60);                                   /* stop at the end of a frame, then for good */\n',
     '   (void)cam_alive();vfe_write(0x110,0);IOSleep(60);                 /* stop at the end of a frame, then for good */\n'),
    (CAM, ' if(camStuck)return CAM_END_STUCK;\n', ' if(camStuck||camDead)return CAM_END_STUCK;\n'),
    (CAM, ' else if(!leoAuxBusOwner||camStuck)cam_say(', ' else if(!leoAuxBusOwner||camStuck||camDead)cam_say('),
    (CAM, '\\n",camStuck?"an earlier test did not stop"', '\\n",camStuck||camDead?"an earlier test did not stop"'),
    (CAM, '   bool ok=cam_identify();\n', '   camStartLimit=IOS6LeoCameraBus::now()+20000000000ULL;            /* a whole step */\n   bool ok=cam_identify();\n'),
    (CAM, '    if(!camStuck&&stage!=5){(void)cam_write(0x0100,0);IOSleep(60);}\n',
     '    if(!camStuck&&stage!=5){if(camExternal&&!camDead)(void)cam_source(false);(void)cam_write(0x0100,0);IOSleep(60);}\n'),
    (CAM, '   camTaker=0;cam_off();result=ok?0:-3;\n', '   camTaker=0;camStartLimit=0;cam_off();if(camDead)camStuck=true;result=ok?0:-3;\n'),
    (CAM, '  cam_off();                                                          /* reset low stops the sensor; no I2C, so no finger can delay this */\n',
     '  cam_off();if(camDead)camStuck=true;                                 /* reset low stops the sensor; no I2C, so no finger can delay this */\n'),
    (TEST, 'ctWhole=r?0U:camSeen.whole;ctTried=0;}\n', 'ctWhole=r?0U:camSeen.whole;} /* ctTried stays: a repeated test takes the next polarity */\n'),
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
