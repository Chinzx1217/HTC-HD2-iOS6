/* The processor's clock follows the work. Included once, by pe_qsd8250_leo.c, before ios6leo_cpu_dark. Own code; the register order is
 * that of Linux acpuclk_set_rate / scpll_set_freq / scpll_power_down / select_clock (acpuclock-scorpion.c of the HD2).
 * Nothing runs without the boot word leo_freq=1 AND a write to kern.leofreq. No timer and no thread of its own: the load is looked at in the
 * timer interrupt that comes anyway. Voltage and bus clock stay as they are. Time comes from the 32768 Hz counter, not from this clock. */
#include "leo_freq.h"
#define LEO_FQ_WINDOW 10000000ULL       /* ns: load is judged over at least 10 ms */
#define LEO_FQ_BOOST 1500000000ULL      /* full speed after a finger, a key or the light */
static volatile uint32_t leo_fq_on,leo_fq_dark,leo_fq_sound,leo_fq_cable=1;
static struct leo_freq_set leo_fq;
static uint32_t leo_fq_now,leo_fq_first,leo_fq_failed,leo_fq_hops,leo_fq_load,leo_fq_try,leo_fq_tried,leo_fq_trials;
static uint64_t leo_fq_since,leo_fq_idle,leo_fq_begin,leo_fq_low,leo_fq_boost,leo_fq_until,leo_fq_again;

static void leo_fq_source(uint32_t source)
{LEO_CK_WR(leo_csr_va,0x104,(LEO_CK_RD(leo_csr_va,0x104)&~6U)|(source<<1));}
static void leo_fq_pll_off(void)
{
 uint32_t v;
 if(!leo_scpll_idle(1U))return;
 v=(LEO_CK_RD(leo_scpll_va,0x4)&~7U)|2U;LEO_CK_WR(leo_scpll_va,0x4,v);
 leo_ck_udelay(10);
 LEO_CK_WR(leo_scpll_va,0x4,v&~7U);
}
/* Interrupts masked. 1 = done; 0 = the PLL did not answer, the core stays on the 128 MHz bus clock. */
static int leo_fq_switch(uint32_t step)
{
 uint32_t v,sel;
 leo_fq_source(2U);                                             /* every change goes by way of the bus clock */
 if(step>=LEO_F_384){
  if((LEO_CK_RD(leo_scpll_va,0x4)&7U)!=7U){                     /* it was off: standby, 384 MHz, then the real step */
   if(!leo_scpll_idle(3U))return 0;
   v=LEO_CK_RD(leo_scpll_va,0x4);LEO_CK_WR(leo_scpll_va,0x4,(v&~7U)|2U);
   leo_ck_udelay(10);
   v=LEO_CK_RD(leo_scpll_va,0x10);LEO_CK_WR(leo_scpll_va,0x10,(v&~0x1FFU)|(0x0AU<<3)|4U);
   v=LEO_CK_RD(leo_scpll_va,0x4);LEO_CK_WR(leo_scpll_va,0x4,v|7U);
   if(!leo_scpll_idle(1U))return 0;
   leo_ck_udelay(15);
  }
  return leo_scpll_hop(step);
 }
 if(step==LEO_F_MODEM){
  const uint32_t shift=((sel=LEO_CK_RD(leo_csr_va,0x104))&1U)?8U:0U;
  v=LEO_CK_RD(leo_csr_va,0x100);LEO_CK_WR(leo_csr_va,0x100,(v&~(0x7FU<<shift))|(0x40U<<shift)); /* modem PLL, divided by 1 */
  LEO_CK_WR(leo_csr_va,0x104,sel^1U);
  leo_fq_source(0U);
 }
 leo_fq_pll_off();
 return 1;
}
static void leo_fq_to(uint32_t step,uint64_t now)
{
 if(step==leo_fq_now)return;
 if(leo_fq_switch(step)){leo_fq_now=step;++leo_fq_hops;}
 else{leo_fq_now=LEO_F_BUS;leo_fq_failed=1;leo_fq_try=0;leo_fq_again=now+1000000000ULL;}
 leo_fq_low=0;
}
/* sched_prim.c, right before WFI (1) and after it (0), interrupts masked */
void ios6leo_freq_idle(int enter)
{
 if(!leo_fq_on)return;
 if(enter)leo_fq_since=mach_absolute_time();
 else if(leo_fq_since){leo_fq_idle+=mach_absolute_time()-leo_fq_since;leo_fq_since=0;}
}
/* In every timer interrupt */
void ios6leo_freq_tick(void)
{
 uint64_t now,took;uint32_t whole,busy,load,lo,hi,want,cur;
 if(!leo_fq_on)return;
 now=mach_absolute_time();
 if(leo_fq_since){leo_fq_idle+=now-leo_fq_since;leo_fq_since=0;}
 if(leo_fq_failed){                                             /* back to the clock of the start, then never touched again */
  if(leo_fq_now!=leo_fq_first&&now>=leo_fq_again)leo_fq_to(leo_fq_first,now);
  return;
 }
 if(leo_fq_try){
  if(now<leo_fq_until)return;
  leo_fq_tried=leo_fq_try;++leo_fq_trials;leo_fq_try=0;leo_fq_begin=now;leo_fq_idle=0;
  leo_fq_to(leo_fq.max,now);return;
 }
 took=now-leo_fq_begin;
 if(took<LEO_FQ_WINDOW)return;
 whole=took>4000000000ULL?4000000U:(uint32_t)took/1000U;
 busy=leo_fq_idle>=took?0U:took-leo_fq_idle>4000000000ULL?4000000U:(uint32_t)(took-leo_fq_idle)/1000U;
 load=busy>=whole?100U:busy*100U/whole;                         /* 4000000 * 100 fits */
 leo_fq_begin=now;leo_fq_idle=0;leo_fq_load=load;cur=leo_fq_now;
 hi=leo_fq.max;lo=leo_fq_dark?leo_fq.dark:leo_fq.min;
 if(leo_fq_cable&&lo<LEO_F_384)lo=LEO_F_384;
 if(leo_fq_sound&&lo<LEO_F_576)lo=LEO_F_576;                    /* a song never waits for the clock */
 if(lo>hi)lo=hi;
 if(now<leo_fq_boost||load>=leo_fq.up){leo_fq_to(hi,now);leo_fq_low=0;return;}
 /* the lowest step that would be busy for not more than up-10 percent */
 for(want=lo;want<hi;want=want==LEO_F_BUS?LEO_F_MODEM:want==LEO_F_MODEM?LEO_F_384:want+1U){
  if(want==LEO_F_MODEM&&lo!=LEO_F_MODEM)continue;               /* only if the user chose it: it needs a trial */
  if(leo_freq_khz(want)/1000U*(leo_fq.up-10U)>=leo_freq_khz(cur)/1000U*load)break;
 }
 if(want>=cur){if(cur<lo||want>cur)leo_fq_to(want,now);leo_fq_low=0;return;}
 if(cur>hi){leo_fq_to(hi,now);return;}
 if(!leo_fq_low)leo_fq_low=now;
 if(now-leo_fq_low>=(uint64_t)leo_fq.down*1000000ULL)leo_fq_to(want,now);
}
/* A finger, a key, the light goes on. Any thread. */
void ios6leo_freq_boost(void)
{
 boolean_t e;uint64_t now;
 if(!leo_fq_on)return;
 e=ml_set_interrupts_enabled(FALSE);
 now=mach_absolute_time();leo_fq_boost=now+LEO_FQ_BOOST;
 if(!leo_fq_failed&&!leo_fq_try)leo_fq_to(leo_fq.max,now);
 ml_set_interrupts_enabled(e);
}
/* From the key timer, which runs anyway */
int ios6leo_freq_active(void){return leo_fq_on!=0;}
void ios6leo_freq_flags(uint32_t dark,uint32_t sound,uint32_t cable){leo_fq_dark=dark;leo_fq_sound=sound;leo_fq_cable=cable;}

static uint32_t leo_fq_have(void)
{
 static int asked,word;
 if(!asked){int w=0;(void)PE_parse_boot_argn("leo_freq",&w,sizeof(w));word=w==1;asked=1;}
 return word&&leo_cpu_map();
}
/* Root only (kern_exec.c). 0 = done */
int ios6leo_freq_set(const struct leo_freq_set *s)
{
 boolean_t e;uint64_t now;int bad=0;
 if(!leo_fq_have())return -1;
 if(s->what==LEO_FREQ_OFF){
  e=ml_set_interrupts_enabled(FALSE);
  if(leo_fq_on&&!leo_fq_failed){leo_fq_try=0;leo_fq_to(leo_fq_first,mach_absolute_time());}
  if(!leo_fq_failed)leo_fq_on=0;                                /* after a failure the tick still has to bring it back */
  ml_set_interrupts_enabled(e);
  return 0;
 }
 now=mach_absolute_time();
 if(s->what==LEO_FREQ_TRY){
  if(!leo_fq_on||leo_fq_failed||leo_fq_try||!leo_freq_good(s->max)||now<LEO_FREQ_SETTLED*1000000000ULL)return -1;
  printf("Leo CPU freq: trial of %u kHz\n",(unsigned)leo_freq_khz(s->max));
  e=ml_set_interrupts_enabled(FALSE);
  now=mach_absolute_time();leo_fq_until=now+LEO_FREQ_SECONDS*1000000000ULL;leo_fq_try=s->max;
  leo_fq_to(s->max,now);
  ml_set_interrupts_enabled(e);
  return leo_fq_failed?-1:0;
 }
 if(s->what!=LEO_FREQ_USE||!leo_freq_fits(s)||leo_fq_failed)return -1;
 if((leo_freq_risky(s->max)||leo_freq_risky(s->min)||leo_freq_risky(s->dark))&&now<LEO_FREQ_SETTLED*1000000000ULL)return -1;
 e=ml_set_interrupts_enabled(FALSE);
 if(!leo_fq_on){
  const uint32_t l=(LEO_CK_RD(leo_scpll_va,0x10)>>3)&0x3fU;
  if(leo_dark_l||((LEO_CK_RD(leo_csr_va,0x104)>>1)&3U)!=1U||(LEO_CK_RD(leo_scpll_va,0x4)&7U)!=7U||l<LEO_F_384||l>LEO_F_998)bad=1;
  else{leo_fq_first=leo_fq_now=l;leo_fq_begin=now;leo_fq_idle=leo_fq_since=leo_fq_low=0;leo_fq_boost=now+LEO_FQ_BOOST;}
 }
 if(!bad){leo_fq=*s;leo_fq_on=1;}
 ml_set_interrupts_enabled(e);
 printf("Leo CPU freq: %s, lowest %u, highest %u, dark %u kHz, up %u%%, down %u ms\n",bad?"clock setup not known, left alone":"in use",
  (unsigned)leo_freq_khz(s->min),(unsigned)leo_freq_khz(s->max),(unsigned)leo_freq_khz(s->dark),(unsigned)s->up,(unsigned)s->down);
 return bad?-1:0;
}
void ios6leo_freq_state(struct leo_freq_state *s)
{
 boolean_t e;uint64_t now;
 bzero(s,sizeof(*s));s->version=LEO_FREQ_VERSION;s->have=leo_fq_have();
 if(!s->have)return;
 e=ml_set_interrupts_enabled(FALSE);
 now=mach_absolute_time();
 s->on=leo_fq_on;s->min=leo_fq.min;s->max=leo_fq.max;s->dark=leo_fq.dark;s->up=leo_fq.up;s->down=leo_fq.down;
 {                                                              /* the real one, out of the registers; 0 = a setup without a name here */
  const uint32_t sel=LEO_CK_RD(leo_csr_va,0x104),source=(sel>>1)&3U,l=(LEO_CK_RD(leo_scpll_va,0x10)>>3)&0x3fU;
  const uint32_t raw=(LEO_CK_RD(leo_csr_va,0x100)>>((sel&1U)?8U:0U))&0x7fU;
  s->now=source==1U?(leo_freq_good(l)?l:0U):source==2U?LEO_F_BUS:source==0U&&raw==0x40U?LEO_F_MODEM:0U;
 }
 s->trying=leo_fq_try;s->left=leo_fq_try&&leo_fq_until>now?(uint32_t)((leo_fq_until-now)>>30)+1U:0U; /* about a second each */
 s->tried=leo_fq_tried;s->trials=leo_fq_trials;s->failed=leo_fq_failed;s->hops=leo_fq_hops;s->load=leo_fq_load;
 ml_set_interrupts_enabled(e);
}
