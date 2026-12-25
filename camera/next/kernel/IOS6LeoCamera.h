#ifndef IOS6_LEO_CAMERA_H
#define IOS6_LEO_CAMERA_H
/* HTC HD2 camera (Samsung S5K3E2FX, I2C 0x10 on the touch bus): bring-up test.
 * Included once, by IOS7LeoHIDTouch.cpp, behind the other users of that bus.
 *
 * Needs the boot argument leo_camera=1; without it the command says so and stops.
 * Nothing runs at boot and nothing stays on. Only the serial commands act:
 *   camera id        pins, 24 MHz clock, reset high, read the chip number, off
 *   camera power     switch the clocks of the picture block (VFE) on, ask the modem
 *                    and the clock controller about them, off again. The block's
 *                    own registers are NOT touched
 *   camera count     also start the sensor and let the camera interface (CAMIF)
 *                    count pixels and lines, 4 sync polarities; no memory access
 *   camera raw [E]   one 648x480 window, 10-bit raw, into a private buffer; only
 *                    numbers are printed. E = polarity 0..3 found by "count"
 *   camera dump      the last raw window as 162x120 grey, hex; then forgotten
 * power, count and raw are refused until "camera id" has found the chip in this boot.
 * A good "camera raw" also remembers E: only then may the app open the camera
 * (IOS6LeoCameraDevice.h, which runs cam_session below). So the first access to the
 * picture block after a start is always one that was typed, never the app's.
 *
 * Rules: every wait has a limit; no interrupt is enabled; clocks only through the
 * modem; GPIO 143 (flash strobe) and the lens motor are never touched; the picture
 * buffer has a guard and is given back only when the bus interface has stopped.
 * The VFE has its own power rail. Nothing here switches or reads it with certainty:
 * see cam_power for what is asked and what that does not prove.
 *
 * Own code. Hardware facts (register numbers, order, sensor values) from the
 * published HD2 Linux 2.6.32 driver. */
#ifndef CAMERA_PC_TEST
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#endif

enum{CAM_MCLK=40,CAM_VFE=41,CAM_AXI=24,CAM_MDC=53};               /* modem clock numbers */
enum{CAM_PC_PIN=37,CAM_PC_ON=50,CAM_PC_OFF=51,CAM_PC_IS_ON=52,CAM_PC_SPEED=58,CAM_PC_KHZ=67,CAM_PC_VFESRC=68}; /* 52 only asks; IOS6LeoGPU.cpp uses it too */
enum{CAM_W=648,CAM_H=480,CAM_ROW=CAM_W/6*8,CAM_BYTES=0x68000,CAM_TW=162,CAM_TH=120};
#define CAM_PA_LOW 0x12000000ULL                                   /* memory the bus interface may write to, same limits as IOS6LeoGPU.cpp */
#define CAM_PA_END 0x2e700000ULL
#define CAM_RESET_BIT (1U<<(144-122))                              /* GPIO 144: OUT 0x814, OE 0x834 */
#define CAM_BLANK 0xa5a5a5a5U

#ifndef CAM_SYNC
#define CAM_SYNC() __asm__ __volatile__("dsb sy":::"memory")
#endif

struct LeoCamReg{uint16_t reg;uint8_t value;};
/* common to both chip versions: 1296x972, 10 bit, lines binned */
static const LeoCamReg leoCamCommon[]={
 {0x0305,0x06},{0x0306,0x00},{0x0301,0x08},{0x0303,0x01},{0x0309,0x08},{0x030b,0x01},
 {0x034c,0x05},{0x034d,0x10},{0x034e,0x03},{0x034f,0xcc},{0x0340,0x03},{0x0341,0xe2},{0x0342,0x0a},{0x0343,0xac},
 {0x0381,0x01},{0x0383,0x01},{0x0385,0x01},{0x0387,0x03},{0x3014,0x06},{0x30c4,0x01},
 {0x3000,0x03},{0x3002,0x02},{0x3004,0x0f},{0x3005,0x05},{0x3006,0x3c},{0x3007,0x8c},{0x3009,0x05},{0x300a,0x3a},
 {0x300c,0x02},{0x300d,0x3e},{0x300f,0x0e},{0x3010,0x46},{0x3011,0x64},{0x3012,0x1e},{0x301d,0x3f},{0x3024,0x04},
 {0x3028,0x40},{0x3070,0xdf},{0x301b,0x73},{0x307e,0x02},{0x30bd,0x06},{0x30c2,0x0b},{0x30ac,0x81},{0x3151,0xe6},
 {0x3029,0x02},{0x30bf,0x00},{0x3022,0x87},{0x3019,0x60},{0x3152,0x08},
 {0x0204,0x00},{0x0205,0x80},{0x0200,0x02},{0x0202,0x03},{0x0203,0x00}};
static const LeoCamReg leoCamEvt4[]={{0x0307,0x83},{0x3001,0x94},{0x3003,0x95},{0x3008,0x93},{0x315a,0x7f},{0x3159,0x0f},{0x3157,0x03},{0x3150,0x50}};
static const LeoCamReg leoCamEvt5[]={
 {0x0307,0xa6},{0x0112,0x0a},{0x0113,0x0a},{0x0344,0},{0x0345,0},{0x0346,0},{0x0347,0},{0x0348,0x0a},{0x0349,0x2f},{0x034a,0x07},{0x034b,0xa7},
 {0x3001,0x99},{0x3003,0x9a},{0x3008,0x26},{0x300b,0x10},{0x300e,0x02},{0x3015,0x00},{0x3072,0x20},
 {0x3060,0x03},{0x3061,0x6c},{0x3062,0x00},{0x3063,0xd6},{0x3023,0x0c},{0x3150,0x50},{0x3157,0x04},{0x3159,0x0f},{0x315a,0xf0},
 {0x309e,0x52},{0x309f,0x3e},{0x30a0,0x03},{0x30a1,0x1f},{0x30a2,0x04},{0x30a3,0x21},{0x30a4,0x04},{0x30a5,0x00},{0x30a6,0x0c},{0x30a7,0x7c},
 {0x30a8,0x04},{0x30a9,0x00},{0x30aa,0x10},{0x30ab,0x84}};

typedef void (*LeoCamEmit)(const char *);
static LeoCamEmit camEmit;
static volatile UInt32 camBusy;
static bool camFound,camStuck;static uint32_t camVersion;           /* 4 or 5 */
static unsigned camClocks;                                          /* bit = clock switched on by us */
static volatile uint32_t *camVfe,*camPad;
static uint8_t *camThumb;
static int camEdges=-1;                                            /* polarity of the last good "camera raw" in this boot */

/* Who gets the pictures of cam_session. All four are called on the session's own thread. */
struct LeoCamTaker{
 void *who;
 unsigned (*quit)(void *);                                         /* not 0 = CAM_END_..., stop now; asked every few ms */
 bool (*wants)(void *);                                            /* is a picture wanted at this moment? */
 void (*take)(void *,const uint8_t *raw,bool last,bool torn);      /* last=false: copy only, may be repeated; last=true: hand it over */
 bool (*light)(void *,uint32_t *lines,uint32_t *gain,bool done);   /* new exposure wanted? done=true: it was written */
};
enum{CAM_END_NONE,CAM_END_CLOSED,CAM_END_NO_TAKER,CAM_END_NO_PICTURE,CAM_END_FAULT,CAM_END_START,CAM_END_SCREEN_OFF,CAM_END_STUCK};
static const LeoCamTaker *camTaker;static uint64_t camStartLimit;
static bool cam_quit(void);

static void cam_say(const char *format,...) __attribute__((format(printf,1,2)));
static void cam_say(const char *format,...)
{
 char text[200];va_list a;va_start(a,format);vsnprintf(text,sizeof(text),format,a);va_end(a);
 IOLog("IOS6LEO CAMERA %s",text);if(camEmit)camEmit(text);
}
/* The only door to the touch driver: its lock, its bus, its GPIO page. */
class IOS6LeoCameraBus{
public:
 static int move(bool write,uint32_t reg,uint8_t *data,uint32_t n)
 {
  IOHIDEventService *touch=leoAuxBusOwner;int r=LEO_TOUCH_NOT_READY;unsigned bad=0;
  if(!touch)return r;
  for(unsigned wait=0;wait<750U;wait++){                          /* 3 s of a finger on the glass at most */
   if(cam_quit())return LEO_TOUCH_NOT_READY;
   IOLockLock(touch->lock);
   r=touch->previousDown?LEO_TOUCH_NOT_READY:write?leo_touch_camera_write(&touch->state,reg,data[0]):leo_touch_camera_read(&touch->state,reg,data,n);
   bool usable=touch->state.ready!=0;
   IOLockUnlock(touch->lock);
   if(r==LEO_TOUCH_OK||r==LEO_TOUCH_ARGUMENT||!usable)return r;
   if(r!=LEO_TOUCH_NOT_READY&&++bad>=3U)return r;
   IOSleep(r==LEO_TOUCH_NOT_READY?4:10);
  }
  return r;
 }
 /* One try, no waiting: while pictures run, a finger on the glass goes first. */
 static int write_now(uint32_t reg,uint32_t value)
 {
  IOHIDEventService *touch=leoAuxBusOwner;if(!touch)return LEO_TOUCH_ARGUMENT;
  IOLockLock(touch->lock);
  int r=touch->previousDown?LEO_TOUCH_NOT_READY:leo_touch_camera_write(&touch->state,reg,value);
  IOLockUnlock(touch->lock);return r;
 }
 static uint64_t now(void){return IOHIDEventService::nowNanoseconds(0);}
 /* Clock controller 0xa8600000, read only. The touch driver has it mapped as region 1. */
 static uint32_t clock_register(uint32_t offset){IOHIDEventService *t=leoAuxBusOwner;return t->readRegister(t,LEO_TOUCH_CLOCK,offset);}
 static uint32_t pin_levels(void){IOHIDEventService *t=leoAuxBusOwner;return t->readRegister(t,LEO_TOUCH_GPIO1,0x850);}
 static void reset(bool high)
 {
  IOHIDEventService *t=leoAuxBusOwner;boolean_t irq=ml_set_interrupts_enabled(FALSE);
  uint32_t v=t->readRegister(t,LEO_TOUCH_GPIO1,0x814);
  t->writeRegister(t,LEO_TOUCH_GPIO1,0x814,high?v|CAM_RESET_BIT:v&~CAM_RESET_BIT);
  t->writeRegister(t,LEO_TOUCH_GPIO1,0x834,t->readRegister(t,LEO_TOUCH_GPIO1,0x834)|CAM_RESET_BIT);
  ml_set_interrupts_enabled(irq);
 }
 static unsigned pins(void)                                         /* out, enabled, seen at the pin */
 {
  IOHIDEventService *t=leoAuxBusOwner;
  return ((t->readRegister(t,LEO_TOUCH_GPIO1,0x814)&CAM_RESET_BIT)?100U:0U)+((t->readRegister(t,LEO_TOUCH_GPIO1,0x834)&CAM_RESET_BIT)?10U:0U)+
   ((t->readRegister(t,LEO_TOUCH_GPIO1,0x864)&CAM_RESET_BIT)?1U:0U);
 }
};
/* Only while cam_session runs: closed, forgotten, screen off, or the start takes too long. */
static bool cam_quit(void)
{return camTaker&&((camStartLimit&&IOS6LeoCameraBus::now()>camStartLimit)||camTaker->quit(camTaker->who)!=0U);}
static int cam_pcom(uint32_t cmd,uint32_t a,uint32_t b,uint32_t *answer)
{
 uint32_t status=0;int r=ios6leo_proc_comm(cmd,&a,&b,&status);if(answer)*answer=a;
 if(r)cam_say("modem refused command %u r=%d status=%u\n",(unsigned)cmd,r,(unsigned)status);
 return r;
}
static int cam_pins(bool on)
{
 int bad=0;
 for(uint32_t pin=0;pin<16U;pin++){                                 /* func, output, pull, strength */
  uint32_t cfg=pin==15U?(on?1U|1U<<14|3U<<15|3U<<17:1U<<14|1U<<17):on?1U|3U<<15|(pin==12U?7U:0U)<<17:1U<<15|1U<<17;
  if(cam_pcom(CAM_PC_PIN,pin<<4|cfg,0,0)){++bad;if(on)break;}
 }
 return bad;
}
static bool cam_clock(unsigned index,uint32_t clock,uint32_t speed)
{
 if(speed&&cam_pcom(CAM_PC_SPEED,clock,speed,0))return false;
 if(cam_pcom(CAM_PC_ON,clock,0,0))return false;
 camClocks|=1U<<index;return true;
}
static void cam_off(void)
{
 static const uint8_t clock[4]={CAM_MCLK,CAM_VFE,CAM_MDC,CAM_AXI};
 IOS6LeoCameraBus::reset(false);IOSleep(2);
 int bad=0;
 for(unsigned i=4;i--;)if((camClocks&(1U<<i))&&!(camStuck&&i)){       /* a bus interface that did not stop keeps its clocks */
  if(cam_pcom(CAM_PC_OFF,clock[i],0,0))++bad;else camClocks&=~(1U<<i);}
 bad+=cam_pins(false);
 cam_say("off: refused=%d clocks left=%x reset pin=%03u\n",bad,camClocks,IOS6LeoCameraBus::pins());
}
static bool cam_write(uint32_t reg,uint32_t value)
{
 uint8_t v=(uint8_t)value;int r=IOS6LeoCameraBus::move(true,reg,&v,1);
 if(r)cam_say("sensor write %04x failed r=%d\n",(unsigned)reg,r);
 return !r;
}
static bool cam_table(const LeoCamReg *t,unsigned n){for(unsigned i=0;i<n;i++)if(!cam_write(t[i].reg,t[i].value))return false;return true;}

/* pins, sensor clock, reset, chip number */
static bool cam_identify(void)
{
 uint32_t khz=0;uint8_t id[2]={0,0},version=0;
 IOS6LeoCameraBus::reset(false);
 if(cam_pins(true)||!cam_clock(0,CAM_MCLK,22))return false;          /* 22 = 24 MHz */
 IOSleep(20);
 (void)cam_pcom(CAM_PC_KHZ,CAM_MCLK,0,&khz);
 IOS6LeoCameraBus::reset(true);IOSleep(20);
 int r=IOS6LeoCameraBus::move(false,0x0000,id,2);
 int r2=r?r:IOS6LeoCameraBus::move(false,0x0002,&version,1);
 cam_say("sensor clock=%u kHz reset pin=%03u id r=%d %02x%02x version r=%d %02x\n",(unsigned)khz,IOS6LeoCameraBus::pins(),r,id[0],id[1],r2,version);
 if(r||r2)return false;
 if(id[0]!=0x3eU||id[1]!=0x2fU){cam_say("not the expected 3e2f\n");return false;}
 camVersion=(version&0xf0U)==0x50U?5U:4U;
 cam_say("S5K3E2FX found, version EVT%u%s\n",(unsigned)camVersion,(version&0xf0U)==0x50U||(version&0xf0U)==0x40U?"":" (unknown value, treated as EVT4)");
 return camFound=true;
}
static bool cam_map(void)
{
 volatile uint32_t **to[2]={&camVfe,&camPad};static const uint32_t pa[2]={0xa0f00000U,0xaa500000U};
 for(unsigned i=0;i<2;i++)if(!*to[i]){                               /* kept for good */
  IOMemoryDescriptor *d=IOMemoryDescriptor::withPhysicalAddress(pa[i],4096,kIODirectionInOut);
  IOMemoryMap *m=d?d->map(kIOMapInhibitCache):0;
  if(!m||!m->getAddress()){cam_say("no register map\n");return false;}
  *to[i]=(volatile uint32_t *)m->getAddress();
 }
 return true;
}
static uint32_t vfe_read(uint32_t reg){uint32_t v=camVfe[reg/4];CAM_SYNC();return v;}
static void vfe_write(uint32_t reg,uint32_t v){camVfe[reg/4]=v;CAM_SYNC();}
static void cam_pad(uint32_t clear,uint32_t set){camPad[0]=(camPad[0]&0x1fffffU&~clear)|set;CAM_SYNC();IOSleep(10);}

/* Clocks of the picture block on, then every question that can be asked WITHOUT touching the block. Refused unless
 *   - the modem says "on" for all three clocks and names a sensible VFE frequency, and
 *   - the clock controller shows the VFE enable bit (Linux clock-wince.c: GLBL_CLK_ENA bit 2, NS register 0x40).
 * NOT proved by this: that the block's power rail is up and its bus side not clamped. The Linux reference has modem commands
 * that switch the VFE rail (71, 72) but none that asks, never uses them on the HD2, and names no status register for it. */
static bool cam_power(void)
{
 static const uint8_t clock[3]={CAM_VFE,CAM_MDC,CAM_AXI};
 uint32_t khz=0,on[3]={0,0,0},before=IOS6LeoCameraBus::clock_register(0);
 if(!cam_clock(1,CAM_VFE,5)||!cam_clock(2,CAM_MDC,0)||!cam_clock(3,CAM_AXI,0))return false; /* 5 = 96 MHz */
 IOSleep(10);
 bool known=true;
 for(unsigned i=0;i<3U;i++)if(cam_pcom(CAM_PC_IS_ON,clock[i],0,&on[i])||!on[i])known=false;
 if(cam_pcom(CAM_PC_KHZ,CAM_VFE,0,&khz)||khz<1000U||khz>200000U)known=false;
 uint32_t enable=IOS6LeoCameraBus::clock_register(0);
 cam_say("modem says VFE=%u MDC=%u AXI=%u, VFE clock %u kHz\n",(unsigned)on[0],(unsigned)on[1],(unsigned)on[2],(unsigned)khz);
 cam_say("clock controller: enable %08x -> %08x vfe-md=%08x vfe-ns=%08x clamp=%08x\n",(unsigned)before,(unsigned)enable,
  (unsigned)IOS6LeoCameraBus::clock_register(0x3c),(unsigned)IOS6LeoCameraBus::clock_register(0x40),(unsigned)IOS6LeoCameraBus::clock_register(0x290));
 if(enable==0xffffffffU||!(enable&4U))known=false;
 cam_say(known?"clocks confirmed; the power rail cannot be asked\n":"NOT confirmed: picture block registers are not touched\n");
 return known;
}
/* From here on the picture block runs on the sensor's pixel clock. Without it a register access may never end, so look at
 * the pins first: 12 pixel clock, 13 line, 14 frame, 15 our own 24 MHz (input register 0x850 = pins 0..15). If not even
 * our own clock can be seen this way, the look says nothing and only a line is printed. */
static bool cam_pixel_clock(void)
{
 uint32_t high=0,low=0;
 for(unsigned i=0;i<4000U;i++){uint32_t v=IOS6LeoCameraBus::pin_levels();high|=v;low|=~v;}
 uint32_t moved=high&low&0xffffU;
 cam_say("sensor streams, pins that move: %04x (1000 pixel clock, 2000 line, 4000 frame, 8000 our clock)\n",(unsigned)moved);
 if((moved&0x8000U)&&!(moved&0x1000U)){cam_say("no pixel clock: picture block is left alone\n");return false;}
 return true;
}
static bool cam_stream(void)
{
 if(!cam_power())return false;
 if(cam_pcom(CAM_PC_VFESRC,0,0,0))return false;                      /* internal clock while the pads are reset */
 cam_say("first register access\n");IOSleep(50);                     /* a dead block would hang here */
 uint32_t version=vfe_read(0),pad=camPad[0];                         /* only reads first */
 if(!version||version==0xffffffffU){cam_say("VFE version %08x: the block does not answer, nothing written\n",(unsigned)version);return false;}
 cam_pad(0xf8082U,2U|3U<<17);cam_pad(0,1U<<20);cam_pad(1U<<20,0);
 cam_say("VFE version %08x, pad register %08x -> %08x\n",(unsigned)version,(unsigned)pad,(unsigned)camPad[0]);
 if(cam_pcom(CAM_PC_VFESRC,1,0,0))return false;
 IOSleep(10);
 if(!cam_write(0x0103,1))return false;
 IOSleep(5);
 if(!cam_write(0x0100,0)||!cam_table(leoCamCommon,sizeof(leoCamCommon)/sizeof(leoCamCommon[0])))return false;
 if(!(camVersion==5U?cam_table(leoCamEvt5,sizeof(leoCamEvt5)/sizeof(leoCamEvt5[0])):cam_table(leoCamEvt4,sizeof(leoCamEvt4)/sizeof(leoCamEvt4[0]))))return false;
 if(!cam_write(0x0100,1))return false;
 IOSleep(100);return cam_pixel_clock();
}
static bool vfe_wait(uint32_t reg,uint32_t bit,unsigned ms)
{for(;;){if(vfe_read(reg)&bit)return true;if(!ms--)return false;IOSleep(1);}}
/* pa 0 = count only: no path to memory is switched on. pong = second buffer, 0 = the same one */
static bool vfe_start(unsigned edges,uint32_t pa,uint32_t pong=0)
{
 if(!pong)pong=pa;
 vfe_write(0x18,0);vfe_write(0x24,0);vfe_write(0x1c,0xffffffffU);vfe_write(0x04,0x3ff);
 if(!vfe_wait(0x20,1U<<9,50)){cam_say("VFE reset not answered, irq=%08x\n",(unsigned)vfe_read(0x20));return false;}
 vfe_write(0x18,0);vfe_write(0x1b4,0x800080);vfe_write(0x1b8,0x800080);vfe_write(0x0c,0xfffff);
 for(uint32_t r=0x2cc;r<=0x2e0;r+=(r==0x2d0?0xcU:4U)){vfe_write(r,0x1f);vfe_write(r+8,0xffffffffU);}
 vfe_write(0x2f0,0);vfe_write(0x2ec,0xffffff);
 const uint32_t x=pa?(1296U-CAM_W)/2U:0,y=pa?(972U-CAM_H)/2U:0,w=pa?CAM_W:1296U,h=pa?CAM_H:972U;
 vfe_write(0x118,0);vfe_write(0x11c,1296U|972U<<16);
 vfe_write(0x120,(x+w-1U)|x<<16);vfe_write(0x124,(y+h-1U)|y<<16);
 vfe_write(0x128,0xffffffffU);vfe_write(0x12c,1);vfe_write(0x130,0);
 for(uint32_t r=0x30;r<0x70;r+=4)vfe_write(r,0);
 if(pa){vfe_write(0x40,pa);vfe_write(0x44,pong);vfe_write(0x48,CAM_H|(CAM_ROW/8U)<<16);vfe_write(0x4c,1U|CAM_H<<4|(CAM_ROW/8U)<<16);}
 vfe_write(0x1b0,1);vfe_write(0x1bc,0x9c);vfe_write(0x1c0,0xca);vfe_write(0x10,4);
 vfe_write(0x114,(edges&3U)<<1|(pa?1U<<10:0));                       /* camera interface straight to the bus */
 vfe_write(0x2c,pa?1U<<5|1U<<8|1U<<10:0);                            /* one path, 10 bit, raw */
 vfe_write(0x14,1);vfe_write(0x1c,0xffffffffU);vfe_write(0x24,pa?2:0);
 vfe_write(0x190,1);if(pa)vfe_write(0x28,1U<<4);
 vfe_write(0x110,5);return true;
}
static bool vfe_stop(void)
{
 vfe_write(0x18,0);vfe_write(0x110,2);vfe_write(0x0c,0);vfe_write(0x104,1);
 bool halted=vfe_wait(0x10c,1U<<5,200);
 if(!halted){camStuck=true;cam_say("bus interface does not stop (%08x): buffer and clocks are kept, no more tests\n",(unsigned)vfe_read(0x10c));return false;}
 vfe_write(0x104,0);vfe_write(0x1c,0xffffffffU);vfe_write(0x04,0x3ef);IOSleep(2);return true;
}
static void cam_status(unsigned edges)
{
 uint32_t irq=vfe_read(0x20),s=vfe_read(0x134);
 cam_say("edges=%u irq=%08x%s%s%s%s%s%s camif=%08x pixels=%u lines=%u\n",edges,(unsigned)irq,irq&2U?" start":"",irq&8U?" end":"",irq&1U?" CAMIF-ERROR":"",
  irq&0x40U?" OVERFLOW":"",irq&0x100000U?" BUS-OVERFLOW":"",irq&0x40000000U?" AXI-ERROR":"",(unsigned)s,(unsigned)(s&0x3fffU),(unsigned)((s>>16)&0x3fffU));
}
static bool cam_count(void)
{
 bool good=false;
 for(unsigned e=0;e<4U;e++){
  if(!vfe_start(e,0))return false;
  IOSleep(150);
  uint32_t irq=vfe_read(0x20);cam_status(e);
  if((irq&0xaU)==0xaU&&!(irq&1U))good=true;
  if(!vfe_stop())return false;
 }
 return good;
}
static uint32_t cam_pixel(const uint8_t *p,uint32_t x,uint32_t y)    /* 6 pixels in 8 bytes, lowest bits first: to be proved */
{uint32_t bit=x%6U*10U;const uint32_t *w=(const uint32_t *)(p+y*CAM_ROW+x/6U*8U);return (bit>=32U?w[1]>>(bit-32U):bit?w[0]>>bit|w[1]<<(32U-bit):w[0])&1023U;}
static bool cam_report(const uint8_t *p)
{
 const uint32_t *w=(const uint32_t *)p;uint32_t untouched=0,guard=0,sum=2166136261U;
 for(uint32_t i=0;i<CAM_ROW*CAM_H/4U;i++){if(w[i]==CAM_BLANK)++untouched;sum=(sum^w[i])*16777619U;}
 for(uint32_t i=CAM_ROW*CAM_H/4U;i<CAM_BYTES/4U;i++)if(w[i]!=CAM_BLANK)++guard;
 cam_say("words not written=%u of %u, guard damaged=%u, sum=%08x\n",(unsigned)untouched,(unsigned)(CAM_ROW*CAM_H/4U),(unsigned)guard,(unsigned)sum);
 for(unsigned c=0;c<4U;c++){
  uint32_t low=1023,high=0;uint64_t total=0;
  for(uint32_t y=c>>1;y<CAM_H;y+=2)for(uint32_t x=c&1U;x<CAM_W;x+=2){uint32_t v=cam_pixel(p,x,y);if(v<low)low=v;if(v>high)high=v;total+=v;}
  cam_say("colour %u: min=%u max=%u mean=%u\n",c,(unsigned)low,(unsigned)high,(unsigned)(total/(CAM_W*CAM_H/4U)));
 }
 if(!camThumb)camThumb=(uint8_t *)IOMalloc(CAM_TW*CAM_TH);
 if(camThumb)for(uint32_t y=0;y<CAM_TH;y++)for(uint32_t x=0;x<CAM_TW;x++)
  camThumb[y*CAM_TW+x]=(uint8_t)((cam_pixel(p,x*4,y*4)+cam_pixel(p,x*4+1,y*4)+cam_pixel(p,x*4,y*4+1)+cam_pixel(p,x*4+1,y*4+1))>>4);
 return !untouched&&!guard;
}
static bool cam_raw(unsigned edges,uint8_t *va,uint32_t pa)
{
 for(uint32_t i=0;i<CAM_BYTES/4U;i++)((volatile uint32_t *)va)[i]=CAM_BLANK;
 CAM_SYNC();
 if(!vfe_start(edges,pa))return false;
 unsigned frames=0;
 while(frames<3U&&vfe_wait(0x20,1U<<18|1U<<30|1U<<20,300)){          /* the third frame has a settled exposure */
  uint32_t irq=vfe_read(0x20);if(irq&(1U<<30|1U<<20))break;
  ++frames;if(frames<3U)vfe_write(0x1c,irq);
 }
 vfe_write(0x110,0);IOSleep(60);                                     /* stop at the end of a frame */
 cam_status(edges);cam_say("frames=%u\n",frames);
 if(!vfe_stop())return false;
 if(!cam_report(va)||frames!=3U)return false;
 camEdges=(int)edges;                                                /* the app may use it from now on */
 return true;
}
static IOBufferMemoryDescriptor *cam_buffer(uint8_t **va,uint32_t *pa)
{
 IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(kIODirectionInOut|kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone|kIOMapInhibitCache,CAM_BYTES,4096);
 if(!m)return 0;
 IOByteCount length=0;uint64_t first=m->getPhysicalSegment(0,&length,kIOMemoryMapperNone);
 bool ok=m->getBytesNoCopy()&&!(first&4095U)&&first>=CAM_PA_LOW&&first+CAM_BYTES<=CAM_PA_END;
 for(uint32_t at=0;ok&&at<CAM_BYTES;at+=4096U){IOByteCount n=0;if(m->getPhysicalSegment(at,&n,kIOMemoryMapperNone)!=first+at)ok=false;}
 if(!ok){m->release();return 0;}
 *va=(uint8_t *)m->getBytesNoCopy();*pa=(uint32_t)first;
 flush_dcache((vm_offset_t)*va,CAM_BYTES,0);return m;
}
static void cam_dump(void)
{
 if(!camThumb){camEmit("no picture kept\n");return;}
 char line[124];
 snprintf(line,sizeof(line),"CAMERA-DUMP %u %u\n",(unsigned)CAM_TW,(unsigned)CAM_TH);camEmit(line);
 for(uint32_t i=0,n=0;i<CAM_TW*CAM_TH;i++){                          /* never through IOLog */
  static const char hex[]="0123456789abcdef";
  line[n++]=hex[camThumb[i]>>4];line[n++]=hex[camThumb[i]&15U];
  if(n==108U||i+1U==CAM_TW*CAM_TH){line[n++]='\n';line[n]=0;camEmit(line);n=0;}
 }
 camEmit("CAMERA-END\n");
 bzero(camThumb,CAM_TW*CAM_TH);IOFree(camThumb,CAM_TW*CAM_TH);camThumb=0;
}
/* ---- running pictures, for the device in IOS6LeoCameraDevice.h ---- */
static IOBufferMemoryDescriptor *camLive[2];static uint8_t *camLiveVa[2];static uint32_t camLivePa[2];
/* Two buffers, taken at the first use and kept until the restart: large single pieces are hard to get a second time. */
static bool cam_live_buffers(void)
{
 for(unsigned i=0;i<2U;i++){
  if(!camLive[i])camLive[i]=cam_buffer(&camLiveVa[i],&camLivePa[i]);
  if(!camLive[i]){cam_say("no %u KB in one piece\n",(unsigned)(CAM_BYTES/1024U));return false;}
  for(uint32_t at=0;at<CAM_BYTES/4U;at++)((volatile uint32_t *)camLiveVa[i])[at]=CAM_BLANK;
 }
 CAM_SYNC();return true;
}
static bool cam_guard(unsigned i)                                    /* behind the picture nothing may have been written */
{
 const uint32_t *w=(const uint32_t *)camLiveVa[i];
 for(uint32_t at=CAM_ROW*CAM_H/4U;at<CAM_BYTES/4U;at++)if(w[at]!=CAM_BLANK)return false;
 return true;
}
/* Exposure of the running sensor: lines 4..986 (of 994), gain 32 = 1x .. 512 = 16x, all in one frame.
 * One of the six writes per call: the bus takes a new transfer only 1.5 ms after the one before (gsensor_gate). */
static bool cam_light_allowed(uint32_t lines,uint32_t gain){return lines>=4U&&lines<=986U&&gain>=32U&&gain<=512U;}
static int cam_light(unsigned step,uint32_t lines,uint32_t gain)
{
 const LeoCamReg t[6]={{0x0104,1},{0x0204,(uint8_t)(gain>>8)},{0x0205,(uint8_t)gain},{0x0202,(uint8_t)(lines>>8)},{0x0203,(uint8_t)lines},{0x0104,0}};
 return IOS6LeoCameraBus::write_now(t[step].reg,t[step].value);
}
/* Runs until somebody says stop, pictures stay away for 2 s, or a fault. CAM_END_... */
static unsigned cam_pictures(const LeoCamTaker *t)
{
 const uint32_t DONE=1U<<18,FATAL=1U<<20|1U<<30|1U<<31,SYNC=1U|1U<<6;  /* bus overflow, AXI error, violation; CAMIF error, overflow */
 uint64_t last=IOS6LeoCameraBus::now(),lit=last;uint32_t seen=0,torn=0,bad=0,lines=0,gain=0;unsigned step=6;
 for(;;){
  unsigned why=t->quit(t->who);if(why)return why;
  uint32_t irq=vfe_read(0x20);uint64_t now=IOS6LeoCameraBus::now();
  if(irq&FATAL){cam_status((unsigned)camEdges);return CAM_END_FAULT;}
  if(irq&SYNC){vfe_write(0x1c,irq&SYNC);if(++bad>60U){cam_status((unsigned)camEdges);return CAM_END_FAULT;}}
  if(irq&DONE){
   vfe_write(0x1c,irq);last=now;bad=0;
   if(++seen>2U&&t->wants(t->who)){                                   /* the first two have no settled exposure */
    unsigned done=(vfe_read(0xc4)&(1U<<5))?0U:1U;                     /* bit set: it fills the second one, so the first is finished */
    if(!cam_guard(done)){cam_say("written behind the picture\n");return CAM_END_FAULT;}
    t->take(t->who,camLiveVa[done],false,false);
    bool late=(vfe_read(0x20)&DONE)!=0;                               /* the next one came during the copy: it may be mixed */
    if(!late||++torn>=3U){t->take(t->who,0,true,late);torn=0;}
   }
  }else if(now-last>2000000000ULL){cam_status((unsigned)camEdges);return CAM_END_NO_PICTURE;}
  if(step<6U){                                                        /* a finger or a busy bus: the same write in the next turn */
   int r=cam_light(step,lines,gain);
   if(r==LEO_TOUCH_OK){if(++step==6U)(void)t->light(t->who,&lines,&gain,true);}
   else if(r!=LEO_TOUCH_NOT_READY){step=6U;lit=now;}                  /* a real bus error: the whole group again after 100 ms */
  }else if(now-lit>100000000ULL&&t->light(t->who,&lines,&gain,false)){
   lit=now;if(cam_light_allowed(lines,gain))step=0;else (void)t->light(t->who,&lines,&gain,true);   /* never written, never asked again */
  }
  IOSleep(4);
 }
}
/* One whole use of the camera on the caller's thread: everything on, pictures, everything off. camBusy must be ours. */
static unsigned cam_session(const LeoCamTaker *t)
{
 unsigned why=CAM_END_START;
 if(camStuck)return CAM_END_STUCK;
 if(!leoAuxBusOwner||!camFound||camEdges<0)return why;
 camStartLimit=IOS6LeoCameraBus::now()+4000000000ULL;camTaker=t;
 if(cam_live_buffers()&&cam_map()){
  if(cam_identify()&&cam_stream()&&!cam_quit()&&vfe_start((unsigned)camEdges,camLivePa[0],camLivePa[1])){
   camStartLimit=0;why=cam_pictures(t);
   vfe_write(0x110,0);IOSleep(60);                                   /* stop at the end of a frame, then for good */
   if(!vfe_stop())why=CAM_END_STUCK;
  }
  if(why==CAM_END_START){unsigned asked=t->quit(t->who);if(asked)why=asked;}
  camTaker=0;camStartLimit=0;
  cam_off();                                                          /* reset low stops the sensor; no I2C, so no finger can delay this */
 }
 camTaker=0;camStartLimit=0;
 if(!camStuck)for(unsigned i=0;i<2U;i++)if(camLive[i])bzero(camLiveVa[i],CAM_BYTES);
 return why;
}
/* stage 0 state, 1 id, 2 count, 3 raw, 4 dump, 5 power. Blocks up to some seconds: call from a thread of its own. */
extern "C" int ios6leo_camera_run(int stage,unsigned edges,LeoCamEmit emit)
{
 int allowed=0;if(!emit)return -1;
 if(!PE_parse_boot_argn("leo_camera",&allowed,sizeof(allowed))||allowed<=0){emit("camera: off, needs leo_camera=1\n");return -4;}
 if(!OSCompareAndSwap(0,1,&camBusy))return -1;
 camEmit=emit;int result=-2;
 if(stage<=0){
  char text[120];snprintf(text,sizeof(text),"camera found=%u version=%u stopped=%u clocks=%x picture kept=%u app may open=%u\n",camFound?1U:0U,(unsigned)camVersion,camStuck?1U:0U,camClocks,camThumb?1U:0U,camFound&&camEdges>=0&&!camStuck?1U:0U);
  emit(text);result=0;
 }else if(stage==4){cam_dump();result=0;}
 else if(!leoAuxBusOwner||camStuck)cam_say("not possible: %s\n",camStuck?"an earlier test did not stop":"no touch bus");
 else if(stage>1&&!camFound)cam_say("run \"camera id\" first\n");
 else{
  IOBufferMemoryDescriptor *buffer=0;uint8_t *va=0;uint32_t pa=0;
  if(stage==3)buffer=cam_buffer(&va,&pa);
  if(stage==3&&!buffer)cam_say("no %u KB in one piece\n",(unsigned)(CAM_BYTES/1024U));
  else if(stage==1||cam_map()){
   bool ok=cam_identify();
   if(ok&&stage>1){
    ok=stage==5?cam_power():cam_stream()&&(stage==2?cam_count():cam_raw(edges,va,pa));
    if(!camStuck&&stage!=5){(void)cam_write(0x0100,0);IOSleep(60);}
   }
   cam_off();result=ok?0:-3;
  }
  if(buffer&&!camStuck){bzero(va,CAM_BYTES);buffer->release();}
 }
 camEmit=0;OSMemoryBarrier();camBusy=0;return result;
}
#endif
