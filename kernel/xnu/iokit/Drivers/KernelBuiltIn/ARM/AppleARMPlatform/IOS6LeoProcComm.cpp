#if defined(BOARD_CONFIG_QSD8250_LEO)
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOPlatformExpert.h>
#include <mach/mach_time.h>
#include <machine/machine_routines.h>
#include "IOS6LeoProcComm.h"
#include "leo_proc_comm.h"
static IOLock *brokerLock;
static IOMemoryDescriptor *devices[3];static IOMemoryMap *maps[3];
static volatile uint32_t *regs[3];static leo_proc_state state;
static uint32_t read(void *,unsigned off){__asm__ __volatile__("dsb sy":::"memory");uint32_t v=regs[0][off/4];__asm__ __volatile__("dsb sy":::"memory");return v;}
static void write(void *,unsigned off,uint32_t v){regs[0][off/4]=v;__asm__ __volatile__("dsb sy":::"memory");}
static void ring(void *){regs[1][0x418/4]=1;__asm__ __volatile__("dsb sy":::"memory");}
static uint64_t now(void *){uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);return ns;}
static void yield(void *){IOSleep(1);}
static int lock(void *){IOLockLock(brokerLock);return 1;}
static void unlock(void *){IOLockUnlock(brokerLock);}
/* Last step of shutdown and restart. Without it the kernel only printed
 * "CPU halted" and looped with the phone on. Same modem commands as the HD2
 * boot loader (HtcLeoPkg PlatformResetLib: PCOM_POWER_DOWN, PCOM_RESET_CHIP). */
extern "C" const char *panicstr;
extern "C" void ios6leo_motor_kill(void);
static int leo_halt_restart(unsigned int type){
 ios6leo_motor_kill();
 if(panicstr||(type!=kPEHaltCPU&&type!=kPERestartCPU))return -1; /* panics end in ios6leo_fatal_restart */
 const uint32_t cmd=type==kPEHaltCPU?10U:3U;
 for(;;){ /* the modem may refuse while the charger is plugged in: keep asking */
  uint32_t a=0,b=0,status=0;int r=ios6leo_proc_comm(cmd,&a,&b,&status);
  IOLog("leo: %s command result=%d status=%u\n",cmd==10U?"power off":"restart",r,(unsigned)status);
  IOSleep(1500);
 }
}
/* After a panic or fatal exception. Polled, no locks, no allocation, interrupts
 * off. A dark screen restarts after 2 s; a lit one keeps the text for 20 s. */
extern "C" int ios6leo_display_is_dark(void);
extern "C" uint64_t Leo_get_timebase(void);
extern "C" void ios6leo_fatal_restart(void){
 (void)ml_set_interrupts_enabled(FALSE);
 ios6leo_motor_kill();
 if(!regs[0]||!regs[1])return;
 const uint64_t hold=(ios6leo_display_is_dark()?2ULL:20ULL)*32768ULL;
 uint64_t begin=Leo_get_timebase();
 while(Leo_get_timebase()-begin<hold){}
 for(unsigned i=0;i<5U;i++){
  begin=Leo_get_timebase();
  while(read(0,0x14)!=1U&&Leo_get_timebase()-begin<32768ULL){}
  write(0,0,3U);write(0,8,0);write(0,12,0);ring(0);
  begin=Leo_get_timebase();
  while(Leo_get_timebase()-begin<65536ULL){}
 }
}
/* Called once by mandatory SDCC2 start before publishing any radio worker.
 * Resources intentionally live for the boot: no teardown of a shared broker. */
int ios6leo_proc_comm_init(void){
 if(brokerLock)return regs[0]&&regs[1]&&regs[2];
 brokerLock=IOLockAlloc();if(!brokerLock)return 0;
 const uint32_t physical[3]={0x00100000U,0xac100000U,0xa8600000U};
 for(unsigned i=0;i<3;i++){
  devices[i]=IOMemoryDescriptor::withPhysicalAddress(physical[i],4096,kIODirectionInOut);
  maps[i]=devices[i]?devices[i]->map(kIOMapInhibitCache):0;
  regs[i]=maps[i]?(volatile uint32_t *)maps[i]->getAddress():0;
  if(!regs[i])return 0;
 }
 PE_halt_restart=leo_halt_restart;
 return 1;
}
uint32_t ios6leo_clock_mask(uint32_t mask,uint32_t bits){
 /* Every native GLBL_CLK_ENA writer uses this single IRQ-safe masked path.
  * Single apps CPU; preserve live changes to all other clock gates. */
 mask&=0x180U;boolean_t irq=ml_set_interrupts_enabled(FALSE);
 __asm__ __volatile__("dsb sy":::"memory");uint32_t old=regs[2][0];
 regs[2][0]=(old&~mask)|(bits&mask);__asm__ __volatile__("dsb sy":::"memory");
 ml_set_interrupts_enabled(irq);return old&mask;
}
int ios6leo_proc_comm(uint32_t cmd,uint32_t *a,uint32_t *b,uint32_t *status){
 if(!brokerLock||!regs[0]||!regs[1]){if(status)*status=UINT32_MAX;return -3;}
 const leo_proc_io io={0,read,write,ring,now,yield,lock,unlock,3000000U};
 return leo_proc_call(&io,&state,cmd,a,b,status);
}
#endif
