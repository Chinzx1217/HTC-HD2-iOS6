"""apply.py [check | write [my-lock] | undo [my-lock]]   flicker of "fps async 2" while the phone is used quickly.
Goes on a tree with show3 + panel-start (B14d). Nothing changes until it is switched on:
  serial "fps smi 1" / "fps smi 0"   the three outputs in SMI / in ordinary memory as today, at once, also while pictures come
  boot argument leo_smi=1            the same as "fps smi 1", from the moment Faster Picture is switched on
Only mode 2 uses SMI; in modes 0 and 1 the outputs are where they were. The mode and the owner's switches are not touched.
Why SMI: HTC's Linux for this phone lets the panel read from SMI (board-htcleo.h: MSM_FB_BASE 0x02500000, 6 MB), a memory of its own.
Our outputs lie in the memory the GPU, the scaler and the processor work in. The first "on" tests the SMI memory; if that fails,
the outputs stay where they are (-4) until the next start.
"fps" shows one more block, "cases": which of the suspected causes really happens. Counting is on with leo_show3=1.
leo_ppp_job accepts three more destinations, exactly these addresses with exactly this size; every other rule is as before."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, W + r'\show3')
import apply as show3  # noqa: E402

PE, PPP, SHOW, SER = show3.PE, show3.PPP, show3.SHOW, show3.SER
JOB = show3.X + r'\pexpert\arm\leo_mdp_ppp.h'
WATCH = show3.X + r'\pexpert\arm\leo_show3_watch.h'
PANEL = show3.X + r'\pexpert\arm\leo_show3_panel.h'
THREE = show3.A + r'\IOS6LeoShow3.h'
GPU = show3.A + r'\IOS6LeoGPU.cpp'
EDITS = [
    # ---- the scaler may write to three fixed places in SMI
    (JOB, 'static int leo_ppp_job(LeoPPPJob *out,', '''/* The panel's outputs in SMI: inside the 6 MB that HTC's Linux for this phone gives the panel (MSM_FB_BASE), nothing else of ours is there. */
#define LEO_SMI_BYTES 1536000U
static uint32_t leo_smi_output(unsigned i){return i==0?0x02500000U:i==1?0x02680000U:i==2?0x02800000U:0U;}
static int leo_smi_ok(uint32_t dst,uint32_t bytes){return bytes==LEO_SMI_BYTES&&(dst==leo_smi_output(0)||dst==leo_smi_output(1)||dst==leo_smi_output(2));}
static int leo_ppp_job(LeoPPPJob *out,'''),
    (JOB, 'src<0x12000000U||dst<0x12000000U ||', 'src<0x12000000U||(dst<0x12000000U&&!leo_smi_ok(dst,dst_bytes)) ||'),
    (JOB, 'int ios6leo_ppp_prepare3(void);\n', 'int ios6leo_ppp_prepare3(void);\nint ios6leo_ppp_smi(int,const LeoPPPIO *);\nuint32_t ios6leo_ppp_output_physical(unsigned);\n'),
    (PPP, 'extern uint64_t sane_size;\n', 'extern uint64_t sane_size;\nvm_offset_t ml_io_map(vm_offset_t,vm_size_t);\n'),
    (PPP, '/* Asynchronous present, caller side: the only writer of the staging buffer\n', '''/* The three outputs in SMI instead of ordinary memory, or back. The caller holds everything that shows pictures and nothing is on its way.
 * on < 0 asks. 0 = done, -3 = not possible now, -4 = the memory test failed: they stay where they are, until the next start.
 * The numbers 0..2 keep their meaning, so an output that is still shown keeps its number busy in both places. */
static uint8_t *smiVA[3];static uint32_t smiPA[3];                       /* the three that are not in use */
static int smiState;static bool smiOn;                                  /* 0 not tested, 1 good, -1 bad */
static void smi_swap(void)
{
 for(unsigned i=0;i<3;i++){uint8_t *v=scratchVA[i];uint32_t p=scratchPA[i];scratchVA[i]=smiVA[i];scratchPA[i]=smiPA[i];smiVA[i]=v;smiPA[i]=p;}
 smiOn=!smiOn;
}
static bool smi_test(const LeoPPPIO *io)
{
 for(unsigned i=0;i<3;i++){smiPA[i]=leo_smi_output(i);smiVA[i]=(uint8_t *)ml_io_map(smiPA[i],LEO_SMI_BYTES);if(!smiVA[i])return false;}
 for(unsigned turn=0;turn<2;turn++){                                    /* first and last word of every page, each with its own number */
  const uint32_t flip=turn?0xffffffffU:0U;
  for(unsigned i=0;i<3;i++)for(uint32_t at=0;at<LEO_SMI_BYTES;at+=4096){*(volatile uint32_t *)(smiVA[i]+at)=(smiPA[i]+at)^flip;*(volatile uint32_t *)(smiVA[i]+at+4092)=(smiPA[i]+at+4092)^flip;}
  io->fence(io->context);
  for(unsigned i=0;i<3;i++)for(uint32_t at=0;at<LEO_SMI_BYTES;at+=4096)
   if(*(volatile uint32_t *)(smiVA[i]+at)!=((smiPA[i]+at)^flip)||*(volatile uint32_t *)(smiVA[i]+at+4092)!=((smiPA[i]+at+4092)^flip)){
    IOLog("IOS6LEO outputs in SMI: memory test failed at %x\\n",(unsigned)(smiPA[i]+at));return false;}
 }
 return true;
}
extern "C" uint32_t ios6leo_ppp_output_physical(unsigned i){return i<3U?scratchPA[i]:0;}
extern "C" int ios6leo_ppp_smi(int on,const LeoPPPIO *io)
{
 if(on<0)return smiOn?1:0;
 if((on!=0)==smiOn)return 0;
 if(!on){smi_swap();return 0;}
 if(!ios6leo_ppp_show3()||state.pending||!io||!ml_get_interrupts_enabled())return -3;
 if(smiState<0)return -4;
 if(!smiState){
  smiState=-1;
  if(!smi_test(io))return -4;
  smi_swap();                                                            /* and now the scaler itself, as at the first picture */
  if(!color_test(io,0x42475241U)||!color_test(io,0x52474241U)){smi_swap();IOLog("IOS6LEO outputs in SMI: scaler test failed\\n");return -4;}
  smiState=1;IOLog("IOS6LEO outputs in SMI: %x %x %x tested, in use\\n",(unsigned)scratchPA[0],(unsigned)scratchPA[1],(unsigned)scratchPA[2]);
  return 0;
 }
 smi_swap();return 0;
}
/* Asynchronous present, caller side: the only writer of the staging buffer
'''),
    # ---- counters
    (WATCH, 'static uint32_t leo_watch_us(uint64_t since)\n', '''/* "cases" of the serial command "fps": which suspected cause of the flicker happens. Counted only, nothing is decided by them. */
enum { CASE_STARTS, CASE_UNDER=CASE_STARTS+2, CASE_KIND=CASE_UNDER+2,   /* outputs in ordinary memory, in SMI; then 0 nothing else ran, 1 scaler, 2 GPU, 3 both */
       CASE_BUSY_OUT=CASE_KIND+4, CASE_NO_START, CASE_ORDER, CASE_PLAIN, CASE_END };
static uint32_t leo_case_n[CASE_END];
static volatile int leo_case_scaling;                                  /* bit 0 the scaler works, bit 1 it did since the last look */
extern volatile uint32_t ios6leo_gpu_turns;                            /* IOS6LeoGPU.cpp: odd while the GPU draws a list */
static uint32_t leo_case_turns;
void ios6leo_show3_case(unsigned what){if(what<CASE_END)++leo_case_n[what];}
static void leo_case_look(uint32_t status)
{
 const uint32_t turns=ios6leo_gpu_turns;const unsigned smi=leo_scanout_physical&&leo_scanout_physical<0x03000000U?1U:0U;
 if(status&LEO_START_BIT)++leo_case_n[CASE_STARTS+smi];
 if(status&LEO_UNDER_BIT){++leo_case_n[CASE_UNDER+smi];++leo_case_n[CASE_KIND+(leo_case_scaling?1U:0U)+((turns&1U)||turns!=leo_case_turns?2U:0U)];}
 leo_case_turns=turns;leo_case_scaling&=1;
}
static uint32_t leo_watch_us(uint64_t since)
'''),
    (WATCH, ' if(status&(LEO_START_BIT|LEO_UNDER_BIT)){', ' leo_case_look(status);\n if(status&(LEO_START_BIT|LEO_UNDER_BIT)){'),
    (PANEL, 'uint32_t ios6leo_show3_dones(uint64_t *at,uint64_t *number)\n', '''int ios6leo_panel_smi(int on)
{
 LeoPPPIO io={0,leo_ppp_read,leo_ppp_write,leo_ppp_fence,leo_ppp_now,leo_ppp_alive,0,leo_wait_burst,0};
 return ios6leo_ppp_smi(on,&io);
}
/* out[0..CASE_END-1] the cases, then the panel's timing as the boot loader left it: line, picture (both in pixel clocks), underflow register */
int ios6leo_show3_cases(uint32_t out[15])
{
 if(!leo_watch||!leo_mdp)return 0;
 boolean_t e=ml_set_interrupts_enabled(FALSE);
 for(unsigned i=0;i<CASE_END;i++)out[i]=leo_case_n[i];
 ml_set_interrupts_enabled(e);
 out[12]=leo_read(0xe0004)>>16;out[13]=leo_read(0xe0008);out[14]=leo_read(0xe002c);return 1;
}
uint32_t ios6leo_show3_dones(uint64_t *at,uint64_t *number)
'''),
    (PANEL, ' if(!ios6leo_ppp_scale3(slot,(unsigned)out,format,&io,output))return leo_graphics_failed(4,0,0,0);\n',
     ''' if(leo_read(0x90008)==ios6leo_ppp_output_physical((unsigned)out))++leo_case_n[CASE_BUSY_OUT];
 leo_case_scaling=3;
 const int scaled=ios6leo_ppp_scale3(slot,(unsigned)out,format,&io,output);
 leo_case_scaling=2;
 if(!scaled)return leo_graphics_failed(4,0,0,0);
'''),
    (PANEL, '  ios6leo_display_pause();if(ios6leo_show3_poll()<0)return 0;\n }\n return 1;\n',
     '  ios6leo_display_pause();if(ios6leo_show3_poll()<0)return 0;\n }\n if(leo_show3_count&&leo_out_front>=0&&!leo_watch_read)++leo_case_n[CASE_NO_START];\n return 1;\n'),
    (GPU, 'extern "C" volatile int ios6leo_gl_break;', 'extern "C" {volatile uint32_t ios6leo_gpu_turns;}  /* odd while a list is drawn: only for the counters of "fps" */\nextern "C" volatile int ios6leo_gl_break;'),
    (GPU, ' uint64_t begin=mach_absolute_time(),ns=0;wr(R_RB_WPTR,wptr);\n for(;;){\n  if(rd(R_CP_INT_STATUS)&CP_ERRORS)break;\n',
     ' uint64_t begin=mach_absolute_time(),ns=0;ios6leo_gpu_turns|=1U;wr(R_RB_WPTR,wptr);\n for(;;){\n  if(rd(R_CP_INT_STATUS)&CP_ERRORS)break;\n'),
    (GPU, '==IDLE_STATUS){lastStatus=IDLE_STATUS;return 0;}\n', '==IDLE_STATUS){lastStatus=IDLE_STATUS;ios6leo_gpu_turns++;return 0;}\n'),
    (GPU, ' dump("GL list");\n', ' ios6leo_gpu_turns++;\n dump("GL list");\n'),
    # ---- iOS side
    (THREE, 'void ios6leo_show3_counters(uint32_t [14]);\n', 'void ios6leo_show3_counters(uint32_t [14]);\nint ios6leo_panel_smi(int);\nvoid ios6leo_show3_case(unsigned);\n'),
    (THREE, 'static bool show3Reserved,show3Worker;\n', '''static bool show3Reserved,show3Worker;
enum { SHOW3_CASE_ORDER=10, SHOW3_CASE_PLAIN=11 };                     /* CASE_ORDER, CASE_PLAIN of leo_show3_watch.h */
static int smiWanted;                                                  /* leo_smi=1 or "fps smi 1"; presentationLock */
/* presentationLock held, nothing on its way. Only mode 2 has its outputs in SMI. */
static int ios7lab_smi_apply(void)
{
    const int want=smiWanted&&asyncMode==2;
    return want==ios6leo_panel_smi(-1)?0:ios6leo_panel_smi(want);
}
'''),
    (THREE, '    uint64_t panelBegin=0;uint32_t seen=ios6leo_show3_dones(0,0);\n', '    uint64_t panelBegin=0;uint32_t seen=ios6leo_show3_dones(0,0),newest=0;\n'),
    (THREE, '        if(s>=0){slots[s].state=SLOT_SCALING;', '        if(s>=0){if(newest&&(int32_t)(slots[s].number-newest)<=0)ios6leo_show3_case(SHOW3_CASE_ORDER);newest=slots[s].number;slots[s].state=SLOT_SCALING;'),
    (THREE, '        if(asyncDegraded||!ios6leo_show3_ready())return -1;\n', '        if(asyncDegraded||!ios6leo_show3_ready()){ios6leo_show3_case(SHOW3_CASE_PLAIN);return -1;}\n'),
    (THREE, 'static void ios7lab_show3_init(void)\n{\n', '''/* Serial command "fps smi 0|1", below 0 only asks: bit 0 wanted, bit 1 in use. Setting: 0 = done, -3 / -4 see ios6leo_ppp_smi */
extern "C" int ios6leo_out_smi(int on)
{
    if(!show3Reserved||!presentationLock)return on<0?0:-3;
    IOLockLock(presentationLock);
    if(on<0){on=(smiWanted?1:0)|(ios6leo_panel_smi(-1)?2:0);IOLockUnlock(presentationLock);return on;}
    if(asyncEnabled){IOLockLock(asyncLock);while(asyncBusy)IOLockSleep(asyncLock,&asyncBusy,THREAD_UNINT);IOLockUnlock(asyncLock);}
    smiWanted=on!=0;
    const int result=ios7lab_smi_apply();
    IOLockUnlock(presentationLock);return result;
}
static void ios7lab_show3_init(void)
{
    (void)PE_parse_boot_argn("leo_smi",&smiWanted,sizeof(smiWanted));
'''),
    (SHOW, '    IOLockUnlock(asyncLock);\n    asyncEnabled=on!=0;\n', '    IOLockUnlock(asyncLock);\n    asyncEnabled=on!=0;\n    (void)ios7lab_smi_apply(); /* nothing unless leo_smi=1 or "fps smi 1" */\n'),
    # ---- serial
    (SER, 'uint32_t ios6leo_panel_start(int on);\n', 'uint32_t ios6leo_panel_start(int on);\nint ios6leo_out_smi(int on);\nint ios6leo_show3_cases(uint32_t out[15]);\n'),
    (SER, '  {uint32_t c=ios6leo_panel_start(-1);usb_printf("panel start command:', '''  if(word(rest,"smi",&mode)){while(*mode==' ')mode++;
   if(*mode=='0'||*mode=='1')usb_printf("fps smi %c result=%d\\n",*mode,ios6leo_out_smi(*mode-'0'));
   else usb_printf("usage: fps smi 0|1 (1: the pictures of mode 2 in SMI memory)\\n");
  }
  {uint32_t c=ios6leo_panel_start(-1);usb_printf("panel start command:'''),
    (SER, '''s[11],s[12],s[13],s[15],s[16],s[17]);
  }
''', '''s[11],s[12],s[13],s[15],s[16],s[17]);
  }
  uint32_t k[15];
  if(ios6leo_show3_cases(k)){
   const int smi=ios6leo_out_smi(-1);
   usb_printf("cases: outputs in %s (smi wanted %d); UNDERFLOW ordinary memory %u of %u refreshes, SMI %u of %u\\n",smi&2?"SMI":"ordinary memory",smi&1,k[2],k[0],k[3],k[1]);
   usb_printf("cases: underflow while nothing else ran %u, scaler %u, GPU %u, both %u\\n",k[4],k[5],k[6],k[7]);
   usb_printf("cases: scaled into the shown output %u, shown without a seen start %u, wrong order %u, ordinary way in mode 2 %u\\n",k[8],k[9],k[10],k[11]);
   usb_printf("panel timing: line %u, picture %u clocks = %u us at 24.576 MHz, underflow register %08x\\n",k[12],k[13],(unsigned)((uint64_t)k[13]*1000ULL/24576ULL),k[14]);
  }
'''),
]


def build(undo=False, start=None):
    show3.EDITS, was = EDITS, show3.EDITS
    try:
        return show3.build(undo, start)
    finally:
        show3.EDITS = was


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    with open(PPP, 'rb') as i:
        there = b'ios6leo_ppp_smi' in i.read()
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
