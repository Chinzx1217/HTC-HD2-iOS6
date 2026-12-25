"""apply.py [check | write [my-lock] | undo [my-lock]]   the phone stays usable while the modem is in RESET.
1. GPU: it is not switched off (30 s without a picture) while the modem does not answer: it could not be switched on again. When the modem dies
   in the middle of it and refuses the first command, the GPU is still powered and is taken into use again without the modem.
   Modem commands: while the modem is in RESET and its mailbox is not ready they fail after 0.25 s without holding the mailbox (before: 1 s, held).
2. Power off and restart (menu, power key, Home + Power, after a panic): as before through the modem. Only when it does not answer: power hold
   line down. HTC's Linux for this phone: board-htcleo.h HTCLEO_GPIO_PS_HOLD 25; board-htcleo.c htcleo_reset(): owner bit GPIOCFG2 + 0x504,
   then the line low; called 5 s after the modem command "in case Radio is dead" (pm.c msm_pm_restart).
3. One line in the log when the modem goes down, one when it is back. Looked at every 5 s and at every modem command. SMSM is only read.
No boot argument: with a healthy modem only the 5 s look is new."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, W + r'\show3')
import apply as show3  # noqa: E402

PE, GPU, PROC = show3.PE, show3.A + r'\IOS6LeoGPU.cpp', show3.A + r'\IOS6LeoProcComm.cpp'
EDITS = [
    # ---- the power hold line
    (PE, 'static vm_offset_t leo_off_gpio,leo_off_smem,leo_off_csr;\n', '''static vm_offset_t leo_off_gpio,leo_off_smem,leo_off_csr;
/* Power without the modem: GPIO 25, the line that holds the phone on, goes down (HTC's Linux, htcleo_reset(): owner bit, then low).
 * Only for a modem that does not answer. Returns after 2 s if the phone is still on. */
static vm_offset_t leo_hold_pin,leo_hold_owner;
void ios6leo_ps_hold(void)
{
 volatile uint32_t *pin=(volatile uint32_t *)(leo_hold_pin+0xc00U),*owner=(volatile uint32_t *)(leo_hold_owner+0x504U);
 boolean_t enabled;uint64_t begin;
 if(!leo_hold_pin||!leo_hold_owner)return;
 enabled=ml_set_interrupts_enabled(FALSE);
 begin=Leo_get_timebase();
 do{*owner|=1U<<(25-16);leo_sync();*pin&=~(1U<<(25-16));leo_sync();}while(Leo_get_timebase()-begin<65536U);
 ml_set_interrupts_enabled(enabled);
}
'''),
    (PE, ' leo_boot_off_init();\n leo_pixels=', ' leo_hold_pin=ml_io_map(0xa9100000U,0x1000U);leo_hold_owner=ml_io_map(0xa8f00000U,0x1000U);\n leo_boot_off_init();\n leo_pixels='),
    (PE, ' unsigned int tries;uint64_t begin;\n (void)ml_set_interrupts_enabled(FALSE);\n', ' unsigned int tries,mute,silent=0;uint64_t begin;\n (void)ml_set_interrupts_enabled(FALSE);\n'),
    (PE, '''  box[2]=0;box[3]=0;leo_sync();box[0]=10U;leo_sync();
  *(volatile uint32_t *)(leo_off_csr+0x418U)=1U;leo_sync();
  leo_boot_off_wait(65536U);
''', '''  mute=box[5]!=1U;
  box[2]=0;box[3]=0;leo_sync();box[0]=10U;leo_sync();
  *(volatile uint32_t *)(leo_off_csr+0x418U)=1U;leo_sync();
  leo_boot_off_wait(65536U);
  if(box[0]!=1U&&(mute||++silent>=3U))ios6leo_ps_hold(); /* no answer at all; a modem that refuses is asked again */
'''),
    # ---- the mailbox
    (PROC, '#include <machine/machine_routines.h>\n#include "IOS6LeoProcComm.h"\n', '#include <machine/machine_routines.h>\n#include <kern/thread_call.h>\n#include <libkern/OSAtomic.h>\n#include "IOS6LeoProcComm.h"\n'),
    (PROC, 'static void unlock(void *){IOLockUnlock(brokerLock);}\n', '''static void unlock(void *){IOLockUnlock(brokerLock);}
/* ---- is the modem alive? SMSM (shared memory item 85: apps, modem, dsp) is only read here */
enum { SMSM_ITEM=85, SMSM_RESET=0x40, SMEM_BYTES=0x100000 };
static volatile uint32_t *smsm;static thread_call_t watchCall;static volatile UInt32 downSaid;static uint32_t lastCommand,lastAt;
static uint32_t seconds(void){return (uint32_t)(now(0)/1000000000ULL);}
static uint32_t smsm_word(unsigned i){__asm__ __volatile__("dsb sy":::"memory");uint32_t v=smsm?smsm[i]:0;__asm__ __volatile__("dsb sy":::"memory");return v;}
static void smsm_find(void)
{
 static IOMemoryDescriptor *d;static IOMemoryMap *m;
 if(smsm||!regs[0])return;
 const uint32_t e=0xd0U+SMSM_ITEM*16U;if(!read(0,e))return;
 const uint32_t off=read(0,e+4U),n=read(0,e+8U);
 if(off<0x20d0U||off>=SMEM_BYTES||n<12U||n>SMEM_BYTES-off||(off&3U)||(off&4095U)>4096U-12U)return;
 if(!d)d=IOMemoryDescriptor::withPhysicalAddress(0x00100000U+(off&~4095U),4096,kIODirectionInOut);
 if(d&&!m)m=d->map(kIOMapInhibitCache|kIOMapReadOnly);
 if(m&&m->getAddress())smsm=(volatile uint32_t *)(m->getAddress()+(off&4095U));
}
/* In RESET and its mailbox not ready: it takes no command. One line when that begins and one when it ends. */
static bool modem_down(void)
{
 const uint32_t modem=smsm_word(1);const bool reset=modem&SMSM_RESET;
 if(reset&&OSCompareAndSwap(0,1,&downSaid))
  IOLog("leo: MODEM DOWN (RESET), seen at %u s: SMSM apps=%x modem=%x dsp=%x, mailbox ready=%x command=%x unanswered=%d, last command %u at %u s. GPU stays on, Wi-Fi/Bluetooth/sound cannot start\\n",
   (unsigned)seconds(),(unsigned)smsm_word(0),(unsigned)modem,(unsigned)smsm_word(2),(unsigned)read(0,0x14),(unsigned)read(0,0),state.uncertain,(unsigned)lastCommand,(unsigned)lastAt);
 else if(!reset&&OSCompareAndSwap(1,0,&downSaid))IOLog("leo: modem is out of RESET, seen at %u s: SMSM modem=%x\\n",(unsigned)seconds(),(unsigned)modem);
 return reset&&read(0,0x14)!=1U;
}
/* May something be switched off that only the modem can switch on again? */
extern "C" int ios6leo_modem_answers(void)
{return regs[0]&&regs[1]&&!state.uncertain&&!(smsm_word(1)&SMSM_RESET)&&read(0,0x14)==1U;}
static void modem_watch(thread_call_param_t,thread_call_param_t)
{
 AbsoluteTime when;
 smsm_find();(void)modem_down();
 clock_interval_to_deadline(5,NSEC_PER_SEC,&when);thread_call_enter_delayed(watchCall,when);
}
extern "C" void ios6leo_ps_hold(void); /* pe_qsd8250_leo.c */
'''),
    (PROC, ''' for(;;){ /* the modem may refuse while the charger is plugged in: keep asking */
''', ''' unsigned silent=0;
 for(;;){ /* the modem may refuse while the charger is plugged in: keep asking */
'''),
    (PROC, '''result=%d status=%u\\n",cmd==10U?"power off":"restart",r,(unsigned)status);
''', '''result=%d status=%u\\n",cmd==10U?"power off":"restart",r,(unsigned)status);
  if(r==0||r==-4)silent=0;else ++silent;                                /* 0, -4: it answered */
  if(silent>=3U||(silent&&modem_down())){
   IOLog("leo: the modem does not answer, power hold line down\\n");IOSleep(100);
   ios6leo_ps_hold();IOLog("leo: still on after the power hold line\\n");
  }
'''),
    (PROC, ' while(Leo_get_timebase()-begin<hold){}\n for(unsigned i=0;i<5U;i++){\n', ' while(Leo_get_timebase()-begin<hold){}\n unsigned silent=0;\n for(unsigned i=0;i<5U;i++){\n'),
    (PROC, '  write(0,0,3U);write(0,8,0);write(0,12,0);ring(0);\n  begin=Leo_get_timebase();\n  while(Leo_get_timebase()-begin<65536ULL){}\n',
     '  const bool mute=read(0,0x14)!=1U;\n  write(0,0,3U);write(0,8,0);write(0,12,0);ring(0);\n  begin=Leo_get_timebase();\n  while(Leo_get_timebase()-begin<65536ULL){}\n'
     '  if(read(0,0)!=1U&&(mute||++silent>=3U))ios6leo_ps_hold();             /* no answer at all */\n'),
    (PROC, ' PE_halt_restart=leo_halt_restart;\n return 1;\n', ' PE_halt_restart=leo_halt_restart;\n watchCall=thread_call_allocate(modem_watch,0);if(watchCall)modem_watch(0,0);\n return 1;\n'),
    (PROC, ' const leo_proc_io io={0,read,write,ring,now,yield,lock,unlock,3000000U};\n return leo_proc_call(&io,&state,cmd,a,b,status);\n',
     ''' if(modem_down()){if(status)*status=UINT32_MAX;IOSleep(250);return -2;}  /* what the 1 s wait would end with; the lock stays free */
 const leo_proc_io io={0,read,write,ring,now,yield,lock,unlock,3000000U};
 lastCommand=cmd;lastAt=seconds();
 const int result=leo_proc_call(&io,&state,cmd,a,b,status);
 if(result&&result!=-4)(void)modem_down();
 return result;
'''),
    # ---- the GPU
    (GPU, '/* true = off. false = not idle, left powered. */\n', '/* true = off. false = not idle, or the modem did not take the command: left powered. */\nextern "C" int ios6leo_modem_answers(void); /* IOS6LeoProcComm.cpp */\nstatic bool leftOn;                         /* the modem refused the first step: rail and both clocks are as they were */\n'),
    (GPU, ' int r=pcom(PCOM_CLK_DISABLE,CLK_IMEM,0,0);r|=pcom(PCOM_CLK_DISABLE,CLK_GRP,0,0);\n',
     ' int r=pcom(PCOM_CLK_DISABLE,CLK_IMEM,0,0);\n if(r==-2||r==-3){leftOn=true;log_clocks("left on, the modem does not answer");return false;} /* never sent */\n r|=pcom(PCOM_CLK_DISABLE,CLK_GRP,0,0);\n'),
    (GPU, ' else{\n  r=power_on();\n  if(r){if(r!=-10)', ''' else{
  /* still powered from the last time, as the clock registers say too (0x84 bit 7: graphics clock, 0x290 bit 2: clamp) */
  if(leftOn&&(clk[0x84/4]&0x80U)&&(clk[0]&8U)&&!(clk[0x290/4]&4U)){r=0;IOLog("IOS6LEO GPU was left on, used again without the modem\\n");}
  else r=power_on();
  leftOn=false;
  if(r){if(r!=-10)'''),
    (GPU, ' if(gpuHeld){(void)power_off(true,false);gpuHeld=false;}\n', ''' if(gpuHeld&&!quarantined&&!ios6leo_modem_answers()){               /* it could not be switched on again; acquire finds it running */
  static bool said;if(!said){said=true;IOLog("IOS6LEO GPU stays on: the modem does not answer\\n");}
 }else if(gpuHeld){(void)power_off(true,false);gpuHeld=false;}
'''),
]


def build(undo=False, start=None):
    was, show3.EDITS = show3.EDITS, EDITS
    try:
        return show3.build(undo, start)
    finally:
        show3.EDITS = was


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    with open(PROC, 'rb') as i:
        there = b'ios6leo_ps_hold' in i.read()
    if there != (mode == 'undo'):
        sys.exit('NOTHING WRITTEN: it is %s in the tree' % ('already' if there else 'not'))
    text = build(mode == 'undo')
    print('%d files, all %d places found' % (len(text), len(EDITS)))
    if mode == 'check':
        return
    if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    for f, t in text.items():
        with open(f, 'wb') as o:
            o.write(t)
    print({'write': 'WRITTEN', 'undo': 'UNDONE'}[mode])


if __name__ == '__main__':
    main()
