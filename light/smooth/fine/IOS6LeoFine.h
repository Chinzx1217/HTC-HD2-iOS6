/* Part of IOS6LeoUSBSerial.cpp. Two questions to the hardware before anything is built on them. Nothing here runs by itself.
 *  fine             reads the panel's colour matrix registers
 * only with the boot argument leo_fine=1, each a few seconds, then everything as before:
 *  fine lamp        does the lamp chip know more than ten levels, does it glide by itself?
 *  fine gain N      the picture at N % (50..100) for 3 s
 *  fine fade        the picture from 100 % to 60 % and back
 * No bus traffic except `fine lamp`: 9 writes in 13 s and 1 to put the level back. */
extern "C" int ios6leo_panel_gain(int percent,uint32_t out[28]);        /* leo_panel_gain.h */
extern "C" int ios6leo_hardware_lamp_byte(uint8_t value);              /* IOS7LeoHIDTouch.cpp */
static volatile UInt32 fineBusy;static int fineWhat;static unsigned fineGain;
static bool fine_lamp(uint8_t value,unsigned ms)
{
 LeoPowerObservation p;bzero(&p,sizeof(p));p.version=1;ios6leo_backlight_observe(&p);
 if(p.available!=1U||!p.applied_level){usb_printf("fine lamp: the screen is off, or the driver is busy\n");return false;}
 int r=ios6leo_hardware_lamp_byte(value);
 usb_printf("fine lamp: %02x result=%d\n",(unsigned)value,r);
 if(r)return false;
 IOSleep(ms);return true;
}
static void fine_thread(void *,wait_result_t)
{
 if(fineWhat==1){
  static const uint8_t order[9]={0x40,0x4f,0x40,0x4f,0x40,0x50,0x10,0x90,0x10};
  for(unsigned i=0;i<9U&&fine_lamp(order[i],1400);i++){}
  /* the level alone, never "lamp on": the screen may have been switched off meanwhile */
  int r=-1;
  for(unsigned i=0;i<20U&&r;i++){
   LeoPowerObservation p;bzero(&p,sizeof(p));p.version=1;ios6leo_backlight_observe(&p);
   if(p.available==1U)r=p.applied_level?ios6leo_hardware_lamp_byte((uint8_t)(leo_backlight_step(p.applied_level)<<4)):0;
   if(r)IOSleep(50);
  }
  usb_printf("fine lamp: level put back, result=%d\nhd2> ",r);
 }else{
  int r=0;
  if(fineWhat==2){r=ios6leo_panel_gain((int)fineGain,0);if(!r)IOSleep(3000);}
  else for(unsigned i=0;i<=80U&&!r;i++){r=ios6leo_panel_gain((int)(i<=40U?100U-i:20U+i),0);IOSleep(60);}
  int off=ios6leo_panel_gain(0,0);
  usb_printf("fine gain: result=%d, off again=%d\nhd2> ",r,off);
 }
 fineBusy=0;
 thread_terminate_self();
}
static void fine_command(const char *rest)
{
 const char *more=0;while(*rest==' ')rest++;
 if(!*rest){
  uint32_t w[28];bzero(w,sizeof(w));int r=ios6leo_panel_gain(-1,w);
  usb_printf("fine: result=%d config=%x\n matrix",r,(unsigned)w[0]);
  for(unsigned i=1;i<28U;i++)usb_printf("%s%x",i==10U?"\n bias ":i==16U?"\n limits ":" ",(unsigned)w[i]);
  usb_printf("\n");return;
 }
 int what=word(rest,"lamp",&more)?1:word(rest,"gain",&more)?2:word(rest,"fade",&more)?3:0,allowed=0;
 unsigned gain=what==2?parse_number(&more):0U;
 if(!what||(what==2&&(gain<50U||gain>100U))){usb_printf("usage: fine [lamp|gain 50..100|fade]\n");return;}
 (void)PE_parse_boot_argn("leo_fine",&allowed,sizeof(allowed));
 if(allowed!=1){usb_printf("fine: only reads without the boot argument leo_fine=1\n");return;}
 if(fineBusy){usb_printf("fine: still running\n");return;}
 thread_t t=THREAD_NULL;fineBusy=1;fineWhat=what;fineGain=gain;
 if(kernel_thread_start_priority(fine_thread,0,31,&t)==KERN_SUCCESS){thread_deallocate(t);usb_printf("fine: started\n");}
 else{fineBusy=0;usb_printf("fine: no thread\n");}
}
