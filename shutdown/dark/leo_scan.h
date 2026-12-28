/* leo_dark_scan=1 (needs leo_dark_panel): while the glass sleeps the display stops reading the picture 60 times a second. Included twice by
 * pe_qsd8250_leo.c: first the way back, which everybody who shows a picture calls, then the stop, which only the thread of IOS6LeoDarkPanel.h calls.
 * LCDC_EN (0xE0000) 0 and 1 as in mdp_lcdc.c of the published htcleo kernel. Its pixel clocks: that kernel knows no number for them on this phone (its
 * calls do nothing), and the display's own clock would take the registers away from the scaler, too. So both stay on.
 * Without the word leo_scan_ever stays 0 and nothing here touches the hardware. */
#ifndef LEO_SCAN_H
#define LEO_SCAN_H
static volatile int leo_scan_ever,leo_scan_off;
static uint64_t leo_scan_used,leo_scan_look;
static uint32_t leo_scan_n[3];                                         /* stopped, started, a try that could not be */
/* Any caller, any state: afterwards the panel reads again, and it goes on for at least a second. */
static void leo_scan_need(void)
{
 if(!leo_scan_ever)return;
 boolean_t e=ml_set_interrupts_enabled(FALSE);
 leo_scan_used=mach_absolute_time();
 if(leo_scan_off){
  leo_write(0x28,(1U<<14)|(1U<<15)|(1U<<16));leo_sync();               /* what is left from before the stop says nothing about the new refresh */
  leo_late_in=0;
  leo_write(0xe0000,1U);leo_sync();leo_scan_off=0;++leo_scan_n[1];
 }
 ml_set_interrupts_enabled(e);
}
#else
/* 1 = it stands. 0 = not now, ask again in 2 ms: it stops only directly after a refresh ended, when no picture is on its way and none was for a second. */
int ios6leo_scan_stop(void);
int ios6leo_scan_stop(void)
{
 uint64_t second=0,fresh=0;int r=0;
 (nanoseconds_to_absolutetime)(1000000000ULL,&second);(nanoseconds_to_absolutetime)(8000000ULL,&fresh);
 boolean_t e=ml_set_interrupts_enabled(FALSE);
 const uint64_t now=mach_absolute_time();
 if(!leo_scan_ever){leo_scan_ever=1;leo_scan_used=now;}
 if(leo_scan_off)r=1;
 else if(leo_mdp&&leo_graphics_owner&&!leo_fatal_active&&!leo_graphics_faulted&&!leo_refresh_pending&&!leo_graphics_late_pending&&!leo_late_pa&&
         !leo_panel_start&&now-leo_scan_used>=second&&leo_read(0xe0000)==1U){
  const uint32_t status=leo_read(0x24);leo_sync();
  leo_watch_status(status,0);
  if((status&LEO_DONE_BIT)&&leo_mdp_ack_done()){
   leo_watch_done(0);                                                  /* the books of the three outputs, as in ios6leo_show3_poll */
   if(leo_scan_look&&now-leo_scan_look<fresh){leo_write(0xe0000,0U);leo_sync();leo_scan_off=1;leo_scan_look=0;++leo_scan_n[0];r=1;}
  }
  if(!r)leo_scan_look=now;
 }else leo_scan_look=0;
 if(!r)++leo_scan_n[2];
 ml_set_interrupts_enabled(e);return r;
}
void ios6leo_scan_start(uint32_t out[3]);
void ios6leo_scan_start(uint32_t out[3])
{leo_scan_need();for(unsigned i=0;out&&i<3U;i++)out[i]=leo_scan_n[i];}
#endif
