#if defined(BOARD_CONFIG_QSD8250_LEO)
/*
 * HTC HD2 (QSD8250) USB device-mode debug serial for the iOS 6 kernel.
 *
 * The MSM HS-USB core is a ChipIdea device controller at 0xA0800000 with an
 * integrated ULPI PHY. This driver exposes one CDC-ACM serial port (Windows
 * 10/11 binds usbser.sys by class, no driver install) that carries:
 *   - the whole kernel console (512 KiB backlog kept from early boot), and
 *   - a small command monitor (help, dmesg, ps, kill, mem, usb, wifi, reboot).
 *
 * Design rules:
 *   - Polled from one background kernel thread. No interrupt is enabled, so a
 *     defect here cannot storm or mask the platform interrupt controller.
 *   - Every hardware wait is bounded. Failure leaves the port absent; it never
 *     blocks boot (the thread starts after AppleARMPE finished registering).
 *   - Boot-arg leo_usb=0 disables the driver completely.
 *   - Register sequence follows the HD2 Linux driver (msm72k_udc.c usb_reset)
 *     and clock-wince.c (USB_HS_CLK: GLBL_CLK_ENA_2 bit 7, NS 0x3e8 = 0xb41).
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOService.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <libkern/OSAtomic.h>
#include <pexpert/pexpert.h>
#include <mach/mach_time.h>
#include <mach/vm_param.h>
#include <machine/machine_routines.h>
#include <kern/clock.h>
#include <stdarg.h>
#include "IOS6LeoBackgroundThread.h"
#include "leo_wifi_runtime.h"

extern "C" {
extern unsigned int vm_page_free_count,vm_page_free_reserved,vm_page_free_target;
extern unsigned int vm_page_active_count,vm_page_inactive_count,vm_page_wire_count;
extern const char version[];
struct proc;
extern int proc_iterate(int,int (*)(struct proc *,void *),void *,int (*)(struct proc *,void *),void *);
extern int proc_pid(struct proc *);
extern int proc_ppid(struct proc *);
extern void proc_name(int,char *,int);
extern struct proc *proc_find(int);
extern int proc_rele(struct proc *);
extern void psignal(struct proc *,int);
extern int vsnprintf(char *,size_t,const char *,va_list);
extern void thread_terminate_self(void);
void ios6leo_usb_log_putc(char c);
int ios6leo_sd_slot_open(const uint8_t *dir11,const uint8_t *name11,uint32_t *sectors,int *detail);
int ios6leo_sd_slot_write(uint32_t logical,const uint8_t *bytes);
int ios6leo_boot_verbose_toggle(void);
void ios6leo_boot_logo_state(unsigned int out[5]);
void ios6leo_boot_keys_state(unsigned int out[2]);
int ios6leo_audio_beep(unsigned hz,unsigned ms);
int ios6leo_audio_mic_test(unsigned ms,uint32_t out[8]);
void ios6leo_audio_last(uint32_t words[8]);
int ios6leo_audio_engine_test(unsigned hz,unsigned ms,uint32_t out[8]);
#include "IOS6LeoAudio.h"
int ios6leo_bt_test(void (*emit)(const char *line),unsigned mode);
void ios6leo_vib_command(int ms,char *out,unsigned cap);
void ios6leo_led_command(unsigned mode,char *out,unsigned cap);
void ios6leo_bt_status(char *out,unsigned cap);
void ios6leo_sd_speed(uint32_t out[8]);
void ios6leo_fps_stats(uint32_t out[16]);
void ios6leo_cpu_info(uint32_t out[8]);
void ios6leo_touch_stats(uint32_t out[8]);
int ios6leo_gpu_run(int stage,int keepRail);
void ios6leo_gpu_status(uint32_t out[4]);
}
/* put: 0 = command mode, 1 = receiving raw file sectors, 2 = discarding the
 * rest of a failed transfer until the host is quiet. */
static volatile UInt32 putActive;

/* ---- console backlog ring (producer may run in any context) ---- */
enum { LEO_USB_RING=1U<<19, LEO_USB_RING_MASK=LEO_USB_RING-1U };
static uint8_t ringBytes[LEO_USB_RING];
static volatile UInt32 ringGuard,ringWrite,ringDrops;
static UInt32 ringRead;
static volatile UInt32 logEnabled=1;

static void ring_put(char c)
{
 if(!OSCompareAndSwap(0,1,&ringGuard)){ringDrops++;return;}
 UInt32 w=ringWrite;ringBytes[w&LEO_USB_RING_MASK]=(uint8_t)c;OSMemoryBarrier();
 ringWrite=w+1;OSMemoryBarrier();ringGuard=0;
}
/* Called by the ARM serial console for every console character. */
void ios6leo_usb_log_putc(char c)
{
 if(!logEnabled||putActive)return;
 if(c=='\n')ring_put('\r');
 ring_put(c);
}
/* Newest console text for the boot verbose switch (interrupt context). */
extern "C" int ios6leo_usb_log_tail(char *out,int max)
{
 UInt32 w=ringWrite,n=w<(UInt32)max?w:(UInt32)max;
 for(UInt32 i=0;i<n;i++)out[i]=(char)ringBytes[(w-n+i)&LEO_USB_RING_MASK];
 return (int)n;
}
static void usb_printf(const char *format,...)
{
 char text[256];va_list args;va_start(args,format);
 int n=vsnprintf(text,sizeof(text),format,args);va_end(args);
 if(n<0)return;if(n>(int)sizeof(text)-1)n=sizeof(text)-1;
 for(int i=0;i<n;i++){if(text[i]=='\n')ring_put('\r');ring_put(text[i]);}
}
extern "C"{extern int ios6leo_stackshot_pid;void ios6leo_stackshot(unsigned int milestone,int (*emit)(void *,const char *,unsigned int),void *ctx);}
static int stack_emit(void *,const char *line,unsigned int n){for(unsigned int i=0;i<n;i++){if(line[i]=='\n')ring_put('\r');ring_put(line[i]);}return 1;}

/* ---- ChipIdea register map (offsets from 0xA0800000) ---- */
enum {
 R_ID=0x000,R_AHBBURST=0x090,R_AHBMODE=0x098,R_USBCMD=0x140,R_USBSTS=0x144,
 R_USBINTR=0x148,R_DEVICEADDR=0x154,R_LISTADDR=0x158,R_ULPI=0x170,
 R_PORTSC=0x184,R_OTGSC=0x1a4,R_USBMODE=0x1a8,R_SETUPSTAT=0x1ac,
 R_PRIME=0x1b0,R_FLUSH=0x1b4,R_STAT=0x1b8,R_COMPLETE=0x1bc,R_CTRL0=0x1c0
};
enum {
 STS_UI=1U<<0,STS_PCI=1U<<2,STS_URI=1U<<6,STS_SLI=1U<<8,
 TD_ACTIVE=1U<<7,TD_HALTED=1U<<6,TD_BUFERR=1U<<5,TD_TXERR=1U<<3,TD_IOC=1U<<15,
 QH_ZLT=1U<<29,QH_IOS=1U<<15,TERMINATE=1U,
 CTRL_TXE=1U<<23,CTRL_TXR=1U<<22,CTRL_TXT_BULK=2U<<18,CTRL_TXT_INT=3U<<18,CTRL_TXS=1U<<16,
 CTRL_RXE=1U<<7,CTRL_RXR=1U<<6,CTRL_RXT_BULK=2U<<2,CTRL_RXS=1U<<0,
 ULPI_RUN=1U<<30,ULPI_WRITE=1U<<29
};
/* Endpoint bit numbers: OUT n = n, IN n = 16+n. Queue head index = 2n / 2n+1. */
enum { EP0_OUT=0,EP0_IN=16,EP1_OUT=1,EP1_IN=17,EP2_IN=18 };

static IOMemoryDescriptor *usbDevice,*clkDevice;
static IOMemoryMap *usbMap,*clkMap;
static volatile uint32_t *usb,*clk;
static IOBufferMemoryDescriptor *dmaMemory;
static volatile uint8_t *dmaVA;static uint32_t dmaPA;
/* DMA layout (uncached, 16 KiB): page0 queue heads + transfer descriptors,
 * page1 ep0 buffer, page2 bulk IN buffer, page3 bulk OUT buffer. */
enum { DMA_BYTES=16384,OFF_TD=0x800,OFF_EP0=0x1000,OFF_TX=0x2000,OFF_RX=0x3000,
       TD_EP0OUT=0,TD_EP0IN=1,TD_TX=2,TD_RX=3,TX_CHUNK=4000,RX_BYTES=512 };

static inline uint32_t rd(unsigned off){return usb[off/4];}
static inline void wr(unsigned off,uint32_t v){usb[off/4]=v;__asm__ __volatile__("dsb sy":::"memory");}
static inline volatile uint32_t *qh(unsigned bit){return (volatile uint32_t *)(dmaVA+64U*((bit&15U)*2U+(bit>15U?1U:0U)));}
static inline volatile uint32_t *td(unsigned n){return (volatile uint32_t *)(dmaVA+OFF_TD+32U*n);}
static inline uint32_t td_pa(unsigned n){return dmaPA+OFF_TD+32U*n;}

/* ---- device state ---- */
static bool configured,highSpeed,txBusy,rxPrimed;
static uint32_t txLength;
static enum { EP0_IDLE,EP0_DATA_IN,EP0_STATUS_OUT,EP0_STATUS_IN,EP0_DATA_OUT } ep0State;
static uint8_t lineCoding[7]={0x00,0xc2,0x01,0x00,0,0,8}; /* 115200 8N1 */
static uint32_t statResets,statSetups,statTx,statRx,statPrimeFail,statErrors;
static char commandLine[224];static unsigned commandLength;

static const uint8_t deviceDescriptor[18]={
 18,1,0x00,0x02,0x02,0x00,0x00,64,
 0x09,0x12,0x32,0x4d, /* 1209:4D32 (pid.codes test range), not an Apple or HTC id */
 0x00,0x01,1,2,3,1
};
static uint8_t configDescriptor[67]={
 9,2,67,0,2,1,0,0xc0,50,
 /* interface 0: CDC communication, ACM */
 9,4,0,0,1,0x02,0x02,0x01,0,
 5,0x24,0x00,0x10,0x01,          /* header, CDC 1.10 */
 5,0x24,0x01,0x00,1,             /* call management, data interface 1 */
 4,0x24,0x02,0x02,               /* ACM: line coding + control line state */
 5,0x24,0x06,0,1,                /* union: master 0, slave 1 */
 7,5,0x82,0x03,16,0,16,          /* interrupt IN ep2 */
 /* interface 1: CDC data */
 9,4,1,0,2,0x0a,0x00,0x00,0,
 7,5,0x01,0x02,0,2,0,            /* bulk OUT ep1 (max packet patched by speed) */
 7,5,0x81,0x02,0,2,0             /* bulk IN  ep1 */
};
static const char *const stringTable[]={"HD2-iOS6","HD2 iOS6 Debug Serial","LEO000001"};

static bool wait_clear(unsigned off,uint32_t bits,unsigned microseconds)
{
 for(unsigned n=0;n<microseconds;n+=10){if(!(rd(off)&bits))return true;IODelay(10);}
 return !(rd(off)&bits);
}
static bool ulpi_write(uint32_t value,uint32_t reg)
{
 wr(R_ULPI,ULPI_RUN|ULPI_WRITE|((reg&255U)<<16)|(value&255U));
 return wait_clear(R_ULPI,ULPI_RUN,20000);
}
static void flush(uint32_t bits)
{
 for(unsigned attempt=0;attempt<3;attempt++){
  wr(R_FLUSH,bits);(void)wait_clear(R_FLUSH,bits,20000);
  if(!(rd(R_STAT)&bits))return;
 }
 statErrors++;
}
static bool prime(unsigned bit,unsigned n,uint32_t bufferPA,uint32_t length)
{
 volatile uint32_t *t=td(n),*q=qh(bit);
 t[0]=TERMINATE;t[1]=(length<<16)|TD_IOC|TD_ACTIVE;
 t[2]=bufferPA;t[3]=(bufferPA+0x1000U)&0xfffff000U;t[4]=(bufferPA+0x2000U)&0xfffff000U;
 t[5]=(bufferPA+0x3000U)&0xfffff000U;t[6]=(bufferPA+0x4000U)&0xfffff000U;
 q[2]=td_pa(n);q[3]=0;__asm__ __volatile__("dsb sy":::"memory");
 for(unsigned attempt=0;attempt<3;attempt++){
  wr(R_PRIME,1U<<bit);
  for(unsigned us=0;us<3000;us+=5){
   if(!(rd(R_PRIME)&(1U<<bit))&&((rd(R_STAT)&(1U<<bit))||!(t[1]&TD_ACTIVE)))return true;
   IODelay(5);
  }
 }
 statPrimeFail++;return false;
}
static void configure_queue_heads(void)
{
 for(unsigned i=0;i<DMA_BYTES;i++)dmaVA[i]=0;
 for(unsigned bit=0;bit<32;bit++){volatile uint32_t *q=qh(bit);q[0]=0;q[2]=TERMINATE;}
 qh(EP0_OUT)[0]=(64U<<16)|QH_ZLT|QH_IOS;qh(EP0_IN)[0]=(64U<<16)|QH_ZLT;
}
static void endpoints_online(void)
{
 uint32_t packet=highSpeed?512U:64U;
 qh(EP1_OUT)[0]=(packet<<16)|QH_ZLT;qh(EP1_OUT)[2]=TERMINATE;qh(EP1_OUT)[3]=0;
 qh(EP1_IN)[0]=(packet<<16)|QH_ZLT;qh(EP1_IN)[2]=TERMINATE;qh(EP1_IN)[3]=0;
 qh(EP2_IN)[0]=(16U<<16)|QH_ZLT;qh(EP2_IN)[2]=TERMINATE;qh(EP2_IN)[3]=0;
 wr(R_CTRL0+4,CTRL_RXE|CTRL_RXR|CTRL_RXT_BULK|CTRL_TXE|CTRL_TXR|CTRL_TXT_BULK);
 wr(R_CTRL0+8,CTRL_RXT_BULK|CTRL_TXE|CTRL_TXR|CTRL_TXT_INT);
 txBusy=false;rxPrimed=prime(EP1_OUT,TD_RX,dmaPA+OFF_RX,RX_BYTES);configured=true;
}
static void endpoints_offline(void)
{
 if(configured)flush((1U<<EP1_OUT)|(1U<<EP1_IN)|(1U<<EP2_IN));
 wr(R_CTRL0+4,0);wr(R_CTRL0+8,0);configured=false;txBusy=false;rxPrimed=false;
}

/* ---- endpoint 0 ---- */
static void ep0_stall(void){wr(R_CTRL0,rd(R_CTRL0)|CTRL_TXS|CTRL_RXS);ep0State=EP0_IDLE;}
static void ep0_status_in(void){ep0State=prime(EP0_IN,TD_EP0IN,dmaPA+OFF_EP0,0)?EP0_STATUS_IN:EP0_IDLE;}
static void ep0_send(const uint8_t *data,uint32_t length,uint32_t requested)
{
 if(length>requested)length=requested;if(length>1024U)length=1024U;
 for(uint32_t i=0;i<length;i++)dmaVA[OFF_EP0+i]=data[i];
 ep0State=prime(EP0_IN,TD_EP0IN,dmaPA+OFF_EP0,length)?EP0_DATA_IN:EP0_IDLE;
}
static void send_string(unsigned index,uint32_t requested)
{
 uint8_t text[66];
 if(index==0){text[0]=4;text[1]=3;text[2]=0x09;text[3]=0x04;ep0_send(text,4,requested);return;}
 if(index>3){ep0_stall();return;}
 const char *s=stringTable[index-1];unsigned n=0;
 while(s[n]&&n<32){text[2+2*n]=(uint8_t)s[n];text[3+2*n]=0;n++;}
 text[0]=(uint8_t)(2+2*n);text[1]=3;ep0_send(text,text[0],requested);
}
static void handle_setup(void)
{
 uint8_t s[8];volatile uint8_t *raw=(volatile uint8_t *)qh(EP0_OUT)+0x28;
 /* Setup tripwire: re-read if a new SETUP arrived during the copy. */
 for(unsigned attempt=0;attempt<8;attempt++){
  wr(R_USBCMD,rd(R_USBCMD)|(1U<<13));
  for(unsigned i=0;i<8;i++)s[i]=raw[i];
  if(rd(R_USBCMD)&(1U<<13))break;
 }
 wr(R_USBCMD,rd(R_USBCMD)&~(1U<<13));
 wr(R_SETUPSTAT,1U);(void)wait_clear(R_SETUPSTAT,1U,5000);
 flush((1U<<EP0_OUT)|(1U<<EP0_IN));ep0State=EP0_IDLE;statSetups++;
 uint8_t type=s[0],request=s[1];
 uint16_t value=(uint16_t)(s[2]|(s[3]<<8)),index=(uint16_t)(s[4]|(s[5]<<8)),length=(uint16_t)(s[6]|(s[7]<<8));
 if((type&0x60)==0x00){ /* standard */
  switch(request){
  case 0:{ /* GET_STATUS */
   uint8_t status[2]={0,0};
   if((type&0x1f)==2){unsigned ep=index&15U;if(ep&&ep<3){uint32_t c=rd(R_CTRL0+4*ep);status[0]=(index&0x80)?((c&CTRL_TXS)?1:0):((c&CTRL_RXS)?1:0);}}
   else if((type&0x1f)==0)status[0]=1; /* self powered */
   ep0_send(status,2,length);return;}
  case 1:case 3: /* CLEAR/SET_FEATURE */
   if((type&0x1f)==2&&value==0){
    unsigned ep=index&15U;
    if(ep&&ep<3){uint32_t c=rd(R_CTRL0+4*ep);
     if(index&0x80)c=(request==3)?(c|CTRL_TXS):((c&~CTRL_TXS)|CTRL_TXR);
     else c=(request==3)?(c|CTRL_RXS):((c&~CTRL_RXS)|CTRL_RXR);
     wr(R_CTRL0+4*ep,c);}
   }
   ep0_status_in();return;
  case 5: /* SET_ADDRESS: latched by hardware after the status stage */
   wr(R_DEVICEADDR,((uint32_t)(value&127U)<<25)|(1U<<24));ep0_status_in();return;
  case 6: /* GET_DESCRIPTOR */
   switch(value>>8){
   case 1:ep0_send(deviceDescriptor,sizeof(deviceDescriptor),length);return;
   case 2:{uint16_t packet=highSpeed?512:64;
    configDescriptor[57]=(uint8_t)packet;configDescriptor[58]=(uint8_t)(packet>>8);
    configDescriptor[64]=(uint8_t)packet;configDescriptor[65]=(uint8_t)(packet>>8);
    ep0_send(configDescriptor,sizeof(configDescriptor),length);return;}
   case 3:send_string(value&255U,length);return;
   default:ep0_stall();return; /* no device qualifier / other speed */
   }
  case 8:{uint8_t c=configured?1:0;ep0_send(&c,1,length);return;}
  case 9: /* SET_CONFIGURATION */
   endpoints_offline();
   if(value==1)endpoints_online();else if(value!=0){ep0_stall();return;}
   ep0_status_in();return;
  case 10:{uint8_t alt=0;ep0_send(&alt,1,length);return;}
  case 11:ep0_status_in();return;
  default:ep0_stall();return;
  }
 }
 if((type&0x60)==0x20){ /* CDC class */
  switch(request){
  case 0x20: /* SET_LINE_CODING */
   if(length==7){ep0State=prime(EP0_OUT,TD_EP0OUT,dmaPA+OFF_EP0,7)?EP0_DATA_OUT:EP0_IDLE;return;}
   ep0_stall();return;
  case 0x21:ep0_send(lineCoding,7,length);return;
  case 0x22:ep0_status_in();return; /* SET_CONTROL_LINE_STATE */
  case 0x23:ep0_status_in();return; /* SEND_BREAK */
  default:ep0_stall();return;
  }
 }
 ep0_stall();
}
static void service_ep0(void)
{
 switch(ep0State){
 case EP0_DATA_IN:
  if(!(td(TD_EP0IN)[1]&TD_ACTIVE))
   ep0State=prime(EP0_OUT,TD_EP0OUT,dmaPA+OFF_EP0+0x800,0)?EP0_STATUS_OUT:EP0_IDLE;
  break;
 case EP0_STATUS_OUT:if(!(td(TD_EP0OUT)[1]&TD_ACTIVE))ep0State=EP0_IDLE;break;
 case EP0_STATUS_IN:if(!(td(TD_EP0IN)[1]&TD_ACTIVE))ep0State=EP0_IDLE;break;
 case EP0_DATA_OUT:
  if(!(td(TD_EP0OUT)[1]&TD_ACTIVE)){
   for(unsigned i=0;i<7;i++)lineCoding[i]=dmaVA[OFF_EP0+i];
   ep0_status_in();
  }
  break;
 default:break;
 }
}

/* ---- command monitor ---- */
extern "C" void Leo_timer_stats(uint32_t out[16]);
extern "C" uint32_t leo_cache_boot[8];
extern "C" unsigned int ios6leo_user_words(int pid,uint32_t va,uint32_t *out,unsigned int count);
static uint64_t uptime_ms(void){uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);return ns/1000000ULL;}
static int ps_callout(struct proc *p,void *)
{
 char name[33];name[0]=0;int pid=proc_pid(p);proc_name(pid,name,sizeof(name));
 usb_printf("%5d %5d %s\n",pid,proc_ppid(p),name);return 0;
}
static unsigned parse_number(const char **text)
{
 const char *p=*text;unsigned value=0;while(*p==' ')p++;
 if(p[0]=='0'&&(p[1]=='x'||p[1]=='X')){p+=2;for(;;p++){unsigned d;char c=*p;
   if(c>='0'&&c<='9')d=c-'0';else if(c>='a'&&c<='f')d=c-'a'+10;else if(c>='A'&&c<='F')d=c-'A'+10;else break;value=value*16+d;}}
 else while(*p>='0'&&*p<='9'){value=value*10+(unsigned)(*p-'0');p++;}
 *text=p;return value;
}
static bool word(const char *line,const char *name,const char **rest)
{
 unsigned n=0;while(name[n]){if(line[n]!=name[n])return false;n++;}
 if(line[n]&&line[n]!=' ')return false;*rest=line+n;return true;
}
/* ---- put: overwrite an existing SD file in place with bytes from the host ---- */
static uint32_t putTotal,putDone,putFill,putCrc;static uint64_t putLastMs;static uint8_t putSector[512];
static bool sfn(const char **text,uint8_t out[11])
{
 const char *p=*text;unsigned n=0,e=0;for(unsigned i=0;i<11;i++)out[i]=' ';
 while(*p&&*p!='/'&&*p!=' '&&*p!='.'){char c=*p++;if(n>=8)return false;if(c>='a'&&c<='z')c-=32;out[n++]=(uint8_t)c;}
 if(!n)return false;
 if(*p=='.'){p++;while(*p&&*p!='/'&&*p!=' '){char c=*p++;if(e>=3)return false;if(c>='a'&&c<='z')c-=32;out[8+e++]=(uint8_t)c;}}
 *text=p;return true;
}
static void put_finish(const char *why,int code,UInt32 next)
{
 putActive=next;putLastMs=uptime_ms();
 usb_printf("\nput %s code=%d sectors=%u crc=%08x\n",why,code,putDone,~putCrc);
 if(!next)usb_printf("hd2> ");
}
static void put_bytes(const volatile uint8_t *bytes,uint32_t count)
{
 putLastMs=uptime_ms();
 for(uint32_t i=0;i<count&&putActive==1U;i++){
  putSector[putFill++]=bytes[i];
  if(putFill<512U)continue;
  putFill=0;
  for(unsigned k=0;k<512U;k++){putCrc^=putSector[k];for(unsigned b=0;b<8U;b++)putCrc=(putCrc>>1)^(0xedb88320U&(0U-(putCrc&1U)));}
  int result=ios6leo_sd_slot_write(putDone,putSector);
  if(result){put_finish("error",result,2U);return;}
  putDone++;
  if(!(putDone&127U))usb_printf("K");
  if(putDone==putTotal){put_finish("done",0,0U);return;}
 }
}
static void put_timeout(void)
{
 if(!putActive)return;
 uint64_t idle=uptime_ms()-putLastMs;
 if(putActive==1U&&idle>15000U)put_finish("timeout",-100,0U);
 else if(putActive==2U&&idle>3000U){putActive=0;usb_printf("hd2> ");}
}
/* ---- wifi: runtime scan / join / status (leo_wifi_runtime.h) ----
 * Every call below only queues a request or copies the controller's last
 * publication under one short lock; the radio work runs on the Wi-Fi worker.
 * Results of scan/join are printed later by wifi_watch from the poll loop. */
static struct leo_wifi_runtime_network wifiTable[LEO_WIFI_RUNTIME_SCAN_MAX];
static unsigned wifiWatch;static uint32_t wifiWatchGeneration;static uint64_t wifiWatchStartMs,wifiWatchPollMs;
static int hex_nibble(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
/* Reads one blank-delimited hex field; returns its byte count or -1. */
static int hex_field(const char **text,uint8_t *out,unsigned max)
{
 const char *p=*text;unsigned n=0;while(*p==' ')p++;
 for(;;){int a=hex_nibble(p[0]);if(a<0)break;int b=hex_nibble(p[1]);if(b<0||n>=max)return -1;out[n++]=(uint8_t)((a<<4)|b);p+=2;}
 if(*p&&*p!=' ')return -1;
 *text=p;return (int)n;
}
static const char *wifi_security(unsigned s){return s==LEO_WIFI_SECURITY_OPEN?"open":s==LEO_WIFI_SECURITY_WPA2_PSK?"wpa2":s==LEO_WIFI_SECURITY_OTHER?"other":"-";}
static void wifi_ssid(const uint8_t *ssid,unsigned n,char text[33],char hex[65])
{
 static const char digits[]="0123456789abcdef";if(n>32U)n=32U;
 for(unsigned i=0;i<n;i++){text[i]=(ssid[i]>=32&&ssid[i]<127)?(char)ssid[i]:'?';hex[2*i]=digits[ssid[i]>>4];hex[2*i+1]=digits[ssid[i]&15U];}
 text[n]=0;hex[2*n]=0;
}
static void wifi_status(void)
{
 static const char *const states[6]={"off","starting","idle","joining","connected","fault"};
 struct leo_wifi_runtime_status s;char text[33],hex[65];
 int r=leo_wifi_runtime_get_status(&s);wifi_ssid(s.ssid,s.ssid_length,text,hex);
 usb_printf("wifi %s%s if=%s cfg=%d fault=%d pending=%x\n",states[s.state<6U?s.state:0U],r?" (driver not running)":"",
  s.interface_name[0]?s.interface_name:"-",(int)s.boot_config,(int)s.fault,(unsigned)s.pending);
 if(s.ssid_length)usb_printf(" network \"%s\" hex=%s %s rssi=%d\n",text,hex,wifi_security(s.security),(int)s.rssi);
 usb_printf(" join attempt=%u result=%d status=%u reason=%u supplicant=%u\n",(unsigned)s.join_attempt,(int)s.join_result,
  (unsigned)s.association_status,(unsigned)s.association_reason,(unsigned)s.supplicant_status);
 usb_printf(" scan %s generation=%u networks=%u result=%d\n",s.scanning?"running":"idle",(unsigned)s.scan_generation,(unsigned)s.scan_count,(int)s.scan_result);
}
static void wifi_table(void)
{
 uint32_t count=0,generation=0;char text[33],hex[65];
 (void)leo_wifi_runtime_get_networks(wifiTable,LEO_WIFI_RUNTIME_SCAN_MAX,&count,&generation);
 usb_printf(" #  RSSI CH SEC   BSSID             SSID (hex)   scan %u, %u networks\n",(unsigned)generation,(unsigned)count);
 for(uint32_t i=0;i<count;i++){
  const struct leo_wifi_runtime_network *n=&wifiTable[i];wifi_ssid(n->ssid,n->ssid_length,text,hex);
  usb_printf("%2u %5d %2u %-5s %02x:%02x:%02x:%02x:%02x:%02x \"%s\" (%s)\n",(unsigned)i,(int)n->rssi,(unsigned)n->channel,wifi_security(n->security),
   n->bssid[0],n->bssid[1],n->bssid[2],n->bssid[3],n->bssid[4],n->bssid[5],text,hex);
 }
}
static void wifi_watch_start(unsigned what)
{
 struct leo_wifi_runtime_status s;(void)leo_wifi_runtime_get_status(&s);
 wifiWatch=what;wifiWatchGeneration=s.scan_generation;wifiWatchStartMs=wifiWatchPollMs=uptime_ms();
}
/* Poll loop, at most four cheap status copies a second while something was
 * asked for. Bounded: scan 45 s, join 60 s (radio start + 30 s association). */
static void wifi_watch(void)
{
 if(!wifiWatch||putActive)return;
 uint64_t t=uptime_ms();if(t-wifiWatchPollMs<250U)return;wifiWatchPollMs=t;
 struct leo_wifi_runtime_status s;(void)leo_wifi_runtime_get_status(&s);
 if(wifiWatch==1U){
  if(!(s.pending&LEO_WIFI_RUNTIME_PENDING_SCAN)&&!s.scanning&&s.scan_generation!=wifiWatchGeneration){
   usb_printf("\nwifi scan done result=%d\n",(int)s.scan_result);wifi_table();
  }else if(t-wifiWatchStartMs>45000U)usb_printf("\nwifi scan: no result after 45 s (state %u fault %d)\n",(unsigned)s.state,(int)s.fault);
  else return;
 }else{
  if(s.pending&(LEO_WIFI_RUNTIME_PENDING_JOIN|LEO_WIFI_RUNTIME_PENDING_RECONNECT)){if(t-wifiWatchStartMs<=60000U)return;}
  if(s.state==LEO_WIFI_RUNTIME_CONNECTED)usb_printf("\nwifi connected if=%s\n",s.interface_name);
  else if(s.state==LEO_WIFI_RUNTIME_FAULT)usb_printf("\nwifi join: driver fault %d, radio off (wifi reconnect to retry)\n",(int)s.fault);
  else if(s.state==LEO_WIFI_RUNTIME_IDLE&&s.join_result)usb_printf("\nwifi join failed result=%d status=%u reason=%u supplicant=%u (driver retries)\n",
   (int)s.join_result,(unsigned)s.association_status,(unsigned)s.association_reason,(unsigned)s.supplicant_status);
  else if(t-wifiWatchStartMs>60000U)usb_printf("\nwifi join: not connected after 60 s (state %u), type wifi\n",(unsigned)s.state);
  else return;
 }
 wifiWatch=0;usb_printf("hd2> ");
}
static void wifi_command(const char *rest)
{
 const char *arg=0;int r;while(*rest==' ')rest++;
 if(!*rest){wifi_status();return;}
 if(word(rest,"scan",&arg)){
  r=leo_wifi_runtime_scan();
  if(r<0){usb_printf("wifi scan refused (%d): driver not running\n",r);return;}
  usb_printf("wifi scan %s; the table prints when it is done (wifi list = last table)\n",r?"already running":"started");wifi_watch_start(1U);
 }else if(word(rest,"list",&arg))wifi_table();
 else if(word(rest,"disconnect",&arg)){r=leo_wifi_runtime_disconnect();usb_printf("wifi disconnect %s (%d)\n",r?"refused":"queued",r);}
 else if(word(rest,"reconnect",&arg)){
  r=leo_wifi_runtime_reconnect();usb_printf("wifi reconnect %s (%d)\n",r?"refused":"queued",r);if(!r)wifi_watch_start(2U);
 }else if(word(rest,"join",&arg)){
  uint8_t ssid[32],pmk[32];int n=-1;unsigned security=0;const char *value=0;
  while(*arg==' ')arg++;
  if(*arg=='#'){ /* row of the last scan table */
   arg++;unsigned row=parse_number(&arg);uint32_t count=0;
   (void)leo_wifi_runtime_get_networks(wifiTable,LEO_WIFI_RUNTIME_SCAN_MAX,&count,0);
   if(row<count&&wifiTable[row].ssid_length&&wifiTable[row].ssid_length<=32U){n=wifiTable[row].ssid_length;for(int i=0;i<n;i++)ssid[i]=wifiTable[row].ssid[i];}
  }else n=hex_field(&arg,ssid,32);
  while(*arg==' ')arg++;
  if(n>0){
   if(word(arg,"open",&value))security=LEO_WIFI_SECURITY_OPEN;
   else if(word(arg,"pass",&value)){
    /* The rest of the line is the passphrase, blanks included. */
    if(*value==' ')value++;unsigned length=0;while(value[length])length++;
    if(!leo_wifi_runtime_pmk(value,length,ssid,(uint32_t)n,pmk))security=LEO_WIFI_SECURITY_WPA2_PSK;
    else usb_printf("wifi join: passphrase must be 8..63 characters\n");
   }else{const char *key=arg;if(hex_field(&key,pmk,32)==32)security=LEO_WIFI_SECURITY_WPA2_PSK;}
  }
  if(!security){
   usb_printf("usage: wifi join <ssid-hex>|#ROW open | <pmk-hex-64> | pass <passphrase>\n");
  }else{
   r=leo_wifi_runtime_join(ssid,(uint32_t)n,security,security==LEO_WIFI_SECURITY_WPA2_PSK?pmk:0);
   usb_printf("wifi join %s (%d)\n",r?"refused":"queued",r);if(!r)wifi_watch_start(2U);
  }
  for(unsigned i=0;i<32;i++)pmk[i]=0;
 }else usb_printf("usage: wifi | wifi scan | wifi list | wifi join ... | wifi disconnect | wifi reconnect\n");
}
static volatile UInt32 beepBusy;static bool beepEar;static unsigned beepHz,beepMs;static volatile int beepResult;
static volatile int aplayBusy;static int aplayResult;static unsigned aplayHz,aplayMs;static uint32_t aplayOut[8];
static void aplay_thread(void *,wait_result_t)
{
 aplayResult=ios6leo_audio_engine_test(aplayHz,aplayMs,aplayOut);aplayBusy=0;
 IOLog("IOS6LEO AUDIO aplay result=%d\n",aplayResult);
 thread_terminate_self();
}
static void beep_thread(void *,wait_result_t)
{
 beepResult=beepEar?ios6leo_audio_ear(beepHz,beepMs):ios6leo_audio_beep(beepHz,beepMs);beepBusy=0;
 IOLog("IOS6LEO AUDIO beep result=%d\n",beepResult);
 thread_terminate_self();
}
static volatile UInt32 micBusy;static unsigned micMs;static volatile int micResult;static uint32_t micOut[8];
static void mic_thread(void *,wait_result_t)
{
 micResult=ios6leo_audio_mic_test(micMs,micOut);micBusy=0;
 IOLog("IOS6LEO AUDIO mic result=%d\n",micResult);
 thread_terminate_self();
}
static volatile UInt32 btBusy;static unsigned btMode;
static void bt_emit(const char *line)
{
 for(const char *p=line;*p;){char part[200];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}
}
static void bt_thread(void *,wait_result_t)
{
 int result=ios6leo_bt_test(bt_emit,btMode);
 usb_printf("bt result=%d\nhd2> ",result);btBusy=0;
 thread_terminate_self();
}
static volatile UInt32 gpuBusy;static int gpuStage,gpuKeep;
static void gpu_thread(void *,wait_result_t)
{
 int result=ios6leo_gpu_run(gpuStage,gpuKeep);
 usb_printf("gpu result=%d\nhd2> ",result);gpuBusy=0;
 thread_terminate_self();
}
static void run_command(const char *line)
{
 const char *rest=0;
 while(*line==' ')line++;
 if(!*line){usb_printf("hd2> ");return;}
 if(word(line,"help",&rest)){
  usb_printf("commands:\n help            this list\n ver             kernel version, uptime\n"
             " dmesg           replay the console backlog\n log on|off      live console output\n"
             " mem             page counters\n ps              process list\n kill PID [SIG]  signal a process (default 15)\n"
             " usb             controller state\n reboot          restart the phone\n clk             timer counters\n");
  usb_printf(" logo [toggle]   boot logo state / switch logo and text\n put PATH N      overwrite an SD file in place (host tool)\n");
  usb_printf(" bt [rom|scan]   Bluetooth chip test (rom: no patch, scan: find devices)\n bt s            Bluetooth driver state (leo_bt=1)\n");
  usb_printf(" vib [MS]        motor on for MS (at most 1000); without MS: state\n led green|amber|blink|off  light for 30 s; led auto, led s\n");
  usb_printf(" wifi            Wi-Fi state, network, RSSI\n wifi scan       scan, then print the table (wifi list = last table)\n"
             " wifi join <ssid-hex>|#ROW open | <pmk-hex-64> | pass <passphrase>\n wifi disconnect | wifi reconnect\n");
 }else if(word(line,"ver",&rest)){
  usb_printf("%s\nuptime %u ms\nboot-args [%s]\n",version,(unsigned)uptime_ms(),PE_boot_args());
 }else if(word(line,"dmesg",&rest)){
  UInt32 w=ringWrite;ringRead=(w>LEO_USB_RING-4096U)?w-(LEO_USB_RING-4096U):0;return;
 }else if(word(line,"log",&rest)){
  while(*rest==' ')rest++;
  if(rest[0]=='o'&&rest[1]=='f'){logEnabled=0;usb_printf("live console off\n");}
  else{logEnabled=1;usb_printf("live console on\n");}
 }else if(word(line,"mem",&rest)){
  usb_printf("pages free=%u active=%u inactive=%u wired=%u reserved=%u target=%u (4 KiB each)\n",
   vm_page_free_count,vm_page_active_count,vm_page_inactive_count,vm_page_wire_count,vm_page_free_reserved,vm_page_free_target);
 }else if(word(line,"ps",&rest)){
  usb_printf("  PID  PPID NAME\n");(void)proc_iterate(1,ps_callout,0,0,0);
 }else if(word(line,"kill",&rest)){
  unsigned pid=parse_number(&rest),sig=parse_number(&rest);if(!sig)sig=15;
  if(pid<2||sig>31){usb_printf("usage: kill PID [SIG], PID >= 2\n");}
  else{struct proc *p=proc_find((int)pid);
   if(!p)usb_printf("no process %u\n",pid);else{psignal(p,(int)sig);proc_rele(p);usb_printf("signal %u sent to %u\n",sig,pid);}}
 }else if(word(line,"usb",&rest)){
  usb_printf("speed=%s configured=%u resets=%u setups=%u tx=%u rx=%u primefail=%u errors=%u ringdrops=%u\n",
   highSpeed?"high":"full",configured?1:0,statResets,statSetups,statTx,statRx,statPrimeFail,statErrors,(unsigned)ringDrops);
  usb_printf("USBCMD=%08x USBSTS=%08x PORTSC=%08x OTGSC=%08x USBMODE=%08x\n",rd(R_USBCMD),rd(R_USBSTS),rd(R_PORTSC),rd(R_OTGSC),rd(R_USBMODE));
  usb_printf("GLBL_CLK_ENA=%08x GLBL_CLK_ENA_2=%08x USBH_NS=%08x\n",clk[0],clk[0x220/4],clk[0x3e8/4]);
 }else if(word(line,"logo",&rest)){
  while(*rest==' ')rest++;
  if(rest[0]=='t')usb_printf("toggle result=%d\n",ios6leo_boot_verbose_toggle());
  unsigned int s[5];ios6leo_boot_logo_state(s);
  unsigned int k[2];ios6leo_boot_keys_state(k);
  usb_printf("logo mode=%u repaints=%u toggles=%u refused=%u gui-owner=%u key-samples=%u key-presses=%u\n",s[0],s[1],s[2],s[3],s[4],k[0],k[1]);
 }else if(word(line,"put",&rest)){
  /* Only boot folders (XNU*) and the Wi-Fi config may be overwritten. */
  static const uint8_t wifi[11]={'H','D','2','W','I','F','I',' ','C','F','G'};
  uint8_t a[11],b[11];bool inDir=false,ok;while(*rest==' ')rest++;
  ok=sfn(&rest,a);if(ok&&*rest=='/'){rest++;inDir=true;ok=sfn(&rest,b);}
  unsigned count=parse_number(&rest);
  if(ok){if(inDir)ok=a[0]=='X'&&a[1]=='N'&&a[2]=='U';else for(unsigned i=0;i<11;i++)if(a[i]!=wifi[i])ok=false;}
  if(!ok||!count)usb_printf("usage: put XNUxxx/NAME.EXT SECTORS | put HD2WIFI.CFG SECTORS, then send SECTORS*512 raw bytes\n");
  else{
   uint32_t sectors=0;int detail=0;int result=ios6leo_sd_slot_open(inDir?a:0,inDir?b:a,&sectors,&detail);
   if(result)usb_printf("put: cannot open file (sd=%d fat=%d)\n",result,detail);
   else if(count>sectors)usb_printf("put: file holds %u sectors, %u requested\n",(unsigned)sectors,count);
   else{putTotal=count;putDone=0;putFill=0;putCrc=0xffffffffU;putLastMs=uptime_ms();
    usb_printf("put ready sectors=%u of %u\n",count,(unsigned)sectors);putActive=1;return;}
  }
 }else if(word(line,"wifi",&rest)){
  wifi_command(rest);
 }else if(word(line,"fps",&rest)){
  /* Two samples one second apart give the rate; the rest are totals. */
  uint32_t a[16],b[16];ios6leo_fps_stats(a);IOSleep(1000);ios6leo_fps_stats(b);
  usb_printf("fps now=%u presented=%u accepted=%u async=%u degraded=%u sync-frames=%u failed=%u waited=%u\n",
   b[0]-a[0],b[1],b[0],b[15]&1U,(b[15]>>1)&1U,b[15]>>8,b[14],b[13]);
  usb_printf("interval <=18ms %u <=25 %u <=35 %u <=50 %u >50 %u\n",b[2],b[3],b[4],b[5],b[6]);
  usb_printf("present  <=10ms %u <=17 %u <=34 %u >34 %u longest=%u us swapend-longest=%u us\n",b[7],b[8],b[9],b[10],b[11],b[12]);
 }else if(word(line,"cpu",&rest)){
  uint32_t c[8];ios6leo_cpu_info(c);
  usb_printf("cpu midr=%08x clk-sel=%08x scpll=%08x core=%u kHz loop=%u MIPS actlr=%08x clidr=%08x l2cr1=%08x\n",
   c[0],c[1],c[2],c[3],c[4],c[5],c[6],c[7]);
 }else if(word(line,"stack",&rest)){
  unsigned pid=parse_number(&rest);
  if(!pid)usb_printf("usage: stack PID\n");
  else{ios6leo_stackshot_pid=(int)pid;ios6leo_stackshot(99,stack_emit,0);ios6leo_stackshot_pid=0;}
 }else if(word(line,"peek",&rest)){
  unsigned pid=parse_number(&rest);uint32_t va=0,w[64];unsigned digits=0;
  while(*rest==' ')rest++;
  for(;;rest++,digits++){char c=*rest;
   if(c>='0'&&c<='9')va=va<<4|(uint32_t)(c-'0');else if(c>='a'&&c<='f')va=va<<4|(uint32_t)(c-'a'+10);else break;}
  unsigned n=parse_number(&rest);if(!n)n=16;if(n>64U)n=64;
  if(!pid||!digits||(va&3U))usb_printf("usage: peek PID HEXADDR [WORDS]\n");
  else{unsigned got=ios6leo_user_words((int)pid,va,w,n);
   for(unsigned i=0;i<got;i++)usb_printf(i%8U==7U||i+1U==got?"%08x\n":i%8U?"%08x ":"%08x ",w[i]);
   if(got<n)usb_printf("(%u of %u words present)\n",got,n);}
 }else if(word(line,"touch",&rest)){
  uint32_t t[8];ios6leo_touch_stats(t);
  usb_printf("touch polls=%u reads=%u reports=%u down=%u move=%u up=%u fast-ticks=%u longest-poll=%u us fast=%u finger=%u taps-kept-still=%u\n",
   t[0],t[1],t[2],t[3],t[4],t[5],t[6],t[7]&0xffffffU,(t[7]>>24)&1U,(t[7]>>25)&1U,t[7]>>26);
 }else if(word(line,"sd",&rest)){
  uint32_t s[8];ios6leo_sd_speed(s);
  usb_printf("sd width=%u clock=%u Hz sectors=%u busy=%u ms last-multi-error=%d fallback=%u flags=%08x readahead-hits=%u\n",
   s[0],s[1],s[2],s[3],(int)s[4],s[5],s[6],s[7]);
  if(s[3])usb_printf("sd average %u KiB/s\n",(unsigned)(((uint64_t)s[2]*500ULL)/s[3]));
 }else if(word(line,"bt",&rest)){
  /* bt = chip test with the firmware patch, bt rom = without it, bt scan =
   * chip test, then a search for devices; bt s = driver state. */
  thread_t t=THREAD_NULL;
  while(*rest==' ')rest++;
  bool rom=rest[0]=='r',scan=rest[0]=='s'&&rest[1]=='c';
  if(rest[0]=='s'&&!scan){static char status[512];status[0]=0;ios6leo_bt_status(status,sizeof(status)-1);status[sizeof(status)-1]=0;
   bt_emit(status);usb_printf("\n");}
  else if(btBusy)usb_printf("bt: still running\n");
  else{btBusy=1;btMode=rom?1U:scan?2U:0U;if(kernel_thread_start_priority(bt_thread,0,31,&t)==KERN_SUCCESS){thread_deallocate(t);usb_printf("bt chip test started\n");}
   else{btBusy=0;usb_printf("bt: no thread\n");}}
 }else if(word(line,"vib",&rest)){
  while(*rest==' ')rest++;
  char text[200];ios6leo_vib_command(*rest>='0'&&*rest<='9'?(int)(parse_number(&rest)&0xffffU):-1,text,sizeof(text));usb_printf("%s",text);
 }else if(word(line,"led",&rest)){
  while(*rest==' ')rest++;
  unsigned mode=rest[0]=='g'?1U:rest[0]=='a'&&rest[1]=='m'?2U:rest[0]=='b'?3U:rest[0]=='o'?0U:rest[0]=='a'?254U:255U;
  char text[260];ios6leo_led_command(mode,text,sizeof(text));
  for(const char *p=text;*p;){char part[120];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}
 }else if(word(line,"gpu",&rest)){
  /* Adreno test, needs boot-arg leo_gpu=1. gpu id = power and chip ID, gpu ring
   * = and command processor, gpu = and fill; "keep" leaves the rail on; gpu s = state. */
  const char *more=0;while(*rest==' ')rest++;
  uint32_t g[4];ios6leo_gpu_status(g);
  int stage=word(rest,"id",&more)?1:word(rest,"ring",&more)?2:3;if(stage==3)more=rest;
  while(*more==' ')more++;
  bool keep=word(more,"keep",&more);
  if(*rest=='s'||gpuBusy)usb_printf("gpu busy=%u result=%d step=%u id=%06x rbbm=%08x\n",(unsigned)gpuBusy,(int)g[0],g[1],g[2],g[3]);
  else if(*more)usb_printf("usage: gpu [id|ring] [keep] | gpu s\n");
  else{thread_t t=THREAD_NULL;gpuBusy=1;gpuStage=stage;gpuKeep=keep;
   if(kernel_thread_start_priority(gpu_thread,0,31,&t)==KERN_SUCCESS){thread_deallocate(t);usb_printf("gpu test started\n");}
   else{gpuBusy=0;usb_printf("gpu: no thread\n");}}
 }else if(word(line,"clk",&rest)){
  uint32_t c[16];Leo_timer_stats(c);
  usb_printf("clk retry=%u back-small=%u back-rebase=%u back-last=%u init-first=%u init-settled=%u init-reads=%u\n"
             "clk count=%u ticks=%08x%08x irq=%u spurious=%u rearm=%u armed=%u match=%u enable=%u uptime=%u ms\n",
             c[0],c[1],c[2],c[3],c[4],c[5],c[6],c[7],c[8],c[9],c[10],c[11],c[12],c[13],c[14],c[15],(unsigned)uptime_ms());
  usb_printf("cache sctlr=%08x clidr=%08x stale-pages=%u first=%08x range=%08x-%08x inv=%u probe=%u\n",
             leo_cache_boot[0],leo_cache_boot[1],leo_cache_boot[2],leo_cache_boot[3],leo_cache_boot[4],leo_cache_boot[5],leo_cache_boot[6],leo_cache_boot[7]);
 }else if(word(line,"astat",&rest)){
  uint32_t e[8];ios6leo_audio_engine_status(e);
  usb_printf("astat %08x %08x %08x %08x %08x %08x %08x %08x\n",e[0],e[1],e[2],e[3],e[4],e[5],e[6],e[7]);
  /* "astat 1" clears the counters after printing them */
  uint32_t c[8+LEO_AUDIO_C_COUNT];const uint32_t *p=c+8;ios6leo_audio_engine_counters(c,parse_number(&rest)==1U);
  usb_printf("feed gaps=%u waits=%u min-queued=%u of %u max-look=%u us played=%u frames in %u.%06u s\n",c[0],c[1],c[2],c[7],c[3],c[4],c[5],c[6]);
  usb_printf("host writes=%u skips=%u skipped=%u back=%u primes=%u dropped=%u holes=%u ahead min=%d now-max=%d lead=%u\n",
             p[LEO_AUDIO_C_CYCLES],p[LEO_AUDIO_C_JUMPS],p[LEO_AUDIO_C_JUMPED],p[LEO_AUDIO_C_BACK],p[LEO_AUDIO_C_PRIMES],p[LEO_AUDIO_C_DROPPED],p[LEO_AUDIO_C_HOLES],
             (int)p[LEO_AUDIO_C_MIN_AHEAD],(int)p[LEO_AUDIO_C_MAX_AHEAD],p[LEO_AUDIO_C_LEAD]);
  usb_printf("host frames=%u max=%u longest-pause=%u us steer=%d ppm max=%u latches=%u sample=%u early=%u\n",
             p[LEO_AUDIO_C_FRAMES],p[LEO_AUDIO_C_FRAMES_MAX],p[LEO_AUDIO_C_LATE_MAX],(int)p[LEO_AUDIO_C_PPM],p[LEO_AUDIO_C_PPM_MAX],p[LEO_AUDIO_C_LATCHES],p[LEO_AUDIO_C_SAMPLE],p[LEO_AUDIO_C_EARLY]);
 }else if(word(line,"aplay",&rest)){
  unsigned hz=parse_number(&rest),ms=parse_number(&rest);if(!ms)ms=2000;
  if(hz>1U&&!aplayBusy){aplayHz=hz;aplayMs=ms;aplayBusy=1;thread_t t=THREAD_NULL;
   if(kernel_thread_start_priority(aplay_thread,0,31,&t)==KERN_SUCCESS){thread_deallocate(t);usb_printf("aplay %u Hz %u ms started; aplay 1 = result\n",hz,ms);}
   else{aplayBusy=0;usb_printf("aplay: no thread\n");}}
  usb_printf("aplay busy=%u result=%d out %08x %08x %08x %08x %08x %08x %08x %08x\n",(unsigned)aplayBusy,aplayResult,
   aplayOut[0],aplayOut[1],aplayOut[2],aplayOut[3],aplayOut[4],aplayOut[5],aplayOut[6],aplayOut[7]);
 }else if(word(line,"beep",&rest)||word(line,"ear",&rest)){
  /* "ear 1000 1000" = the same tone, quiet, through the earpiece */
  /* Speaker self-test on its own thread: it blocks for seconds. */
  unsigned hz=parse_number(&rest),ms=parse_number(&rest);if(!hz)hz=1000;if(!ms)ms=1000;
  uint32_t a[8];ios6leo_audio_last(a);
  if(rest[0]==' '||hz==1U||beepBusy){/* "beep 1" = report only */}
  else{beepEar=line[0]=='e';beepHz=hz;beepMs=ms;beepBusy=1;thread_t t=THREAD_NULL;
   if(kernel_thread_start_priority(beep_thread,0,31,&t)==KERN_SUCCESS){thread_deallocate(t);usb_printf("%s %u Hz %u ms started; beep 1 = result\n",beepEar?"ear":"beep",hz,ms);}
   else{beepBusy=0;usb_printf("beep: no thread\n");}}
  usb_printf("audio busy=%u result=%d stage=%u status=%08x flags=%02x written=%u done=%u acdb=%u pmic=%08x pmicfail=%u\n",
   (unsigned)beepBusy,beepResult,a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7]);
 }else if(word(line,"mic",&rest)){
  /* Microphone self-test on its own thread; "mic 1" = last result only. */
  unsigned ms=parse_number(&rest);if(!ms)ms=1000;
  if(ms==1U||micBusy||beepBusy){}
  else{micMs=ms;micBusy=1;thread_t t=THREAD_NULL;
   if(kernel_thread_start_priority(mic_thread,0,31,&t)==KERN_SUCCESS){thread_deallocate(t);usb_printf("mic %u ms started; mic 1 = result\n",ms);}
   else{micBusy=0;usb_printf("mic: no thread\n");}}
  usb_printf("mic busy=%u result=%d stage=%u status=%08x buffers=%u samples=%u min=%d max=%d meanabs=%u flags=%03x\n",
   (unsigned)micBusy,micResult,micOut[0],micOut[1],micOut[2],micOut[3],(int)micOut[4],(int)micOut[5],micOut[6],micOut[7]);
 }else if(word(line,"reboot",&rest)){
  usb_printf("restarting\n");IOSleep(300);PEHaltRestart(kPERestartCPU);
 }else usb_printf("unknown command, try: help\n");
 usb_printf("hd2> ");
}
static void receive_bytes(uint32_t count)
{
 for(uint32_t i=0;i<count;i++){
  if(putActive==1U){put_bytes(dmaVA+OFF_RX+i,count-i);return;}
  if(putActive){putLastMs=uptime_ms();return;}
  char c=(char)dmaVA[OFF_RX+i];
  if(c=='\r'||c=='\n'){
   if(c=='\n'&&!commandLength)continue;
   usb_printf("\n");commandLine[commandLength]=0;commandLength=0;run_command(commandLine);
  }else if(c==8||c==127){if(commandLength){commandLength--;usb_printf("\b \b");}}
  else if(c>=32&&commandLength<sizeof(commandLine)-1){commandLine[commandLength++]=c;char echo[2]={c,0};usb_printf("%s",echo);}
 }
}
static void service_data(void)
{
 if(!configured)return;
 if(rxPrimed&&!(td(TD_RX)[1]&TD_ACTIVE)){
  uint32_t info=td(TD_RX)[1];rxPrimed=false;
  if(!(info&(TD_HALTED|TD_BUFERR|TD_TXERR))){uint32_t count=RX_BYTES-((info>>16)&0x7fffU);if(count<=RX_BYTES){statRx+=count;receive_bytes(count);}}
  else statErrors++;
 }
 put_timeout();wifi_watch();
 if(!rxPrimed)rxPrimed=prime(EP1_OUT,TD_RX,dmaPA+OFF_RX,RX_BYTES);
 if(txBusy&&!(td(TD_TX)[1]&TD_ACTIVE)){
  uint32_t info=td(TD_TX)[1];txBusy=false;
  if(info&(TD_HALTED|TD_BUFERR|TD_TXERR))statErrors++;else statTx+=txLength;
 }
 if(!txBusy){
  UInt32 w=ringWrite;
  if(w-ringRead>LEO_USB_RING-64U)ringRead=w-(LEO_USB_RING-64U); /* overwritten backlog */
  uint32_t count=w-ringRead;if(count>TX_CHUNK)count=TX_CHUNK;
  if(count){
   for(uint32_t i=0;i<count;i++)dmaVA[OFF_TX+i]=ringBytes[(ringRead+i)&LEO_USB_RING_MASK];
   if(prime(EP1_IN,TD_TX,dmaPA+OFF_TX,count)){ringRead+=count;txLength=count;txBusy=true;}
  }
 }
}

/* ---- controller bring-up ---- */
static bool controller_reset(void)
{
 /* USB_HS_CLK as HD2 Linux clock-wince.c: NS source/divider, then branch gate. */
 uint32_t ena=clk[0],ena2=clk[0x220/4],ns=clk[0x3e8/4];
 IOLog("IOS6LEO USB clocks before: GLBL_CLK_ENA=%08x GLBL_CLK_ENA_2=%08x USBH_NS=%08x\n",ena,ena2,ns);
 if(!(ena2&(1U<<7))||(ns&0xfffU)!=0xb41U){
  boolean_t irq=ml_set_interrupts_enabled(FALSE);
  clk[0x3e8/4]=(clk[0x3e8/4]&0xfffff000U)|0xb41U;__asm__ __volatile__("dsb sy":::"memory");
  clk[0x220/4]=clk[0x220/4]|(1U<<7);__asm__ __volatile__("dsb sy":::"memory");
  ml_set_interrupts_enabled(irq);IOSleep(5);
 }
 uint32_t id=rd(R_ID);
 IOLog("IOS6LEO USB core id=%08x\n",id);
 if(id==0U||id==0xffffffffU){IOLog("IOS6LEO USB core not readable; port left untouched\n");return false;}
 if(((id&0x3fU)^((id>>8)&0x3fU))!=0x3fU)IOLog("IOS6LEO USB core id is not the usual ChipIdea pattern; continuing\n");
 wr(R_USBINTR,0);
 wr(R_USBCMD,2U);
 if(!wait_clear(R_USBCMD,2U,200000)){IOLog("IOS6LEO USB controller reset timeout\n");return false;}
 IOSleep(10);
 wr(R_AHBBURST,0);wr(R_AHBMODE,0);
 wr(R_USBMODE,0x12U);IOSleep(1);
 wr(R_PORTSC,0x80000000U); /* ULPI PHY */
 static const uint8_t phy[4][2]={{0x0c,0x31},{0x30,0x32},{0x1d,0x0d},{0x1d,0x10}}; /* htcleo_phy_init_seq */
 for(unsigned i=0;i<4;i++)if(!ulpi_write(phy[i][0],phy[i][1]))IOLog("IOS6LEO USB ULPI write %02x timeout\n",phy[i][1]);
 configure_queue_heads();
 wr(R_LISTADDR,dmaPA);
 wr(R_USBINTR,0);       /* polled: no interrupt source enabled */
 wr(R_SETUPSTAT,rd(R_SETUPSTAT));wr(R_COMPLETE,rd(R_COMPLETE));wr(R_USBSTS,rd(R_USBSTS));
 configured=false;txBusy=false;rxPrimed=false;ep0State=EP0_IDLE;
 wr(R_USBCMD,0x00080001U); /* run, D+ pull-up */
 IOLog("IOS6LEO USB device controller running PORTSC=%08x OTGSC=%08x\n",rd(R_PORTSC),rd(R_OTGSC));
 return true;
}
static bool allocate(void)
{
 usbDevice=IOMemoryDescriptor::withPhysicalAddress(0xa0800000U,4096,kIODirectionInOut);
 clkDevice=IOMemoryDescriptor::withPhysicalAddress(0xa8600000U,4096,kIODirectionInOut);
 usbMap=usbDevice?usbDevice->map(kIOMapInhibitCache):0;clkMap=clkDevice?clkDevice->map(kIOMapInhibitCache):0;
 usb=usbMap?(volatile uint32_t *)usbMap->getAddress():0;clk=clkMap?(volatile uint32_t *)clkMap->getAddress():0;
 if(!usb||!clk)return false;
 IOOptionBits options=kIODirectionInOut|kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone|kIOMapInhibitCache;
 dmaMemory=IOBufferMemoryDescriptor::withOptions(options,DMA_BYTES,4096);
 if(!dmaMemory)return false;
 uint32_t covered=0;uint64_t first=0;
 while(covered<DMA_BYTES){
  IOByteCount length=0;uint64_t physical=dmaMemory->getPhysicalSegment(covered,&length,kIOMemoryMapperNone);
  if(!length||(covered==0&&(physical&4095U)))return false;
  if(covered==0)first=physical;else if(physical!=first+covered)return false;
  covered+=(uint32_t)length;
 }
 if(first<0x12000000ULL||first>0x2e700000ULL-DMA_BYTES)return false;
 dmaVA=(volatile uint8_t *)dmaMemory->getBytesNoCopy();dmaPA=(uint32_t)first;
 return dmaVA!=0;
}
static uint32_t idleMark;static uint64_t idleSince;
static void worker(void *,wait_result_t)
{
 IOSleep(1500); /* let storage and display registration finish first */
 /* A kernel thread continuation must never return. */
 if(!allocate()){IOLog("IOS6LEO USB resources unavailable; debug serial disabled\n");thread_terminate_self();return;}
 if(!controller_reset()){IOLog("IOS6LEO USB debug serial disabled\n");thread_terminate_self();return;}
 usb_printf("\n[HD2 iOS6 debug serial ready, type help]\nhd2> ");
 for(;;){
  uint32_t status=rd(R_USBSTS);if(status)wr(R_USBSTS,status);
  if(status&STS_URI){
   statResets++;
   /* Keep SETUPSTAT: a slow poll can see the reset only after the host's
    * first SETUP has already arrived; clearing it would lose that request. */
   wr(R_COMPLETE,rd(R_COMPLETE));
   (void)wait_clear(R_PRIME,0xffffffffU,5000);wr(R_FLUSH,0xffffffffU);(void)wait_clear(R_FLUSH,0xffffffffU,20000);
   wr(R_CTRL0+4,0);wr(R_CTRL0+8,0);configured=false;txBusy=false;rxPrimed=false;ep0State=EP0_IDLE;
  }
  if(status&STS_PCI)highSpeed=((rd(R_PORTSC)>>26)&3U)==2U;
  uint32_t complete=rd(R_COMPLETE);if(complete)wr(R_COMPLETE,complete);
  if(rd(R_SETUPSTAT)&1U)handle_setup();
  service_ep0();
  service_data();
  /* During a transfer poll the next packet briefly before sleeping. */
  if(putActive==1U&&configured){
   bool ready=false;
   for(unsigned spin=0;spin<60U&&!ready;spin++){ready=rxPrimed&&!(td(TD_RX)[1]&TD_ACTIVE);if(!ready)IODelay(50);}
   if(!ready)IOSleep(1);
  }else{
   /* Poll fast only while the host is actually talking; an idle or
    * unplugged port wakes the CPU 100 times a second instead of 500. */
   uint32_t mark=statRx+statTx+statSetups;uint64_t now=uptime_ms();
   if(mark!=idleMark){idleMark=mark;idleSince=now;}
   IOSleep(!configured?5:(now-idleSince>3000U?10:2));
  }
 }
}
void ios6leo_register_usb_serial(IOService *)
{
 int enabled=1;(void)PE_parse_boot_argn("leo_usb",&enabled,sizeof(enabled));
 if(!enabled){IOLog("IOS6LEO USB debug serial disabled by leo_usb=0\n");return;}
 thread_t thread=THREAD_NULL;
 if(kernel_thread_start_priority(worker,0,81 /* BASEPRI_KERNEL: tiny poll, must answer the host in time */,&thread)==KERN_SUCCESS)thread_deallocate(thread);
}
#endif
