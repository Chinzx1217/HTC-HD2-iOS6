/* "fps async 2", panel side, part of pe_qsd8250_leo.c. One thread only (show3_thread in IOS6LeoShow3.h), and never while the
 * ordinary way shows a picture: every user of that one first waits until the thread has nothing on its way.
 * scale one picture into a free output -> wait until the picture before is on the panel -> kick -> next, without waiting. */
static uint32_t leo_show3_count;                                       /* pictures whose done was seen */
static uint64_t leo_show3_at,leo_show3_number;
static uint64_t leo_show3_now[7],leo_show3_panel[7],leo_show3_begin,leo_show3_panel_begin;

void ios6leo_show3_watch(void){leo_watch=1;}
int ios6leo_show3_ready(void)
{return leo_watch&&leo_graphics_owner&&!leo_graphics_late_pending&&ios6leo_ppp_show3()&&ios7leo_display_ready();}
uint32_t ios6leo_show3_dones(uint64_t *at,uint64_t *number)
{if(at)*at=leo_show3_at;if(number)*number=leo_show3_number;return leo_show3_count;}
void ios6leo_show3_counters(uint32_t out[WATCH_END])
{boolean_t e=ml_set_interrupts_enabled(FALSE);for(unsigned i=0;i<WATCH_END;i++)out[i]=leo_watch_n[i];ml_set_interrupts_enabled(e);}

/* 1 the picture on its way is on the panel, 0 not yet or nothing on its way, -1 failed (noted as in the ordinary way) */
int ios6leo_show3_poll(void)
{
 if(leo_fatal_active||leo_graphics_faulted||leo_graphics_late_pending)return -1;
 if(!leo_refresh_pending){                                             /* later dones: outputs become free */
  boolean_t e=ml_set_interrupts_enabled(FALSE);
  uint32_t status=leo_read(0x24);leo_sync();leo_watch_status(status,0);
  int ok=1;if(status&LEO_DONE_BIT){ok=leo_mdp_ack_done();if(ok)leo_watch_done(0);else leo_graphics_faulted=1;}
  ml_set_interrupts_enabled(e);
  if(!ok)return leo_graphics_failed(6,0,0,0)-1;
  return 0;
 }
 uint64_t number=0,limit=0;(nanoseconds_to_absolutetime)(100000000ULL,&limit);
 int late=mach_absolute_time()-leo_watch_kick>=limit;
 int r=leo_graphics_try_complete(&number,late);
 if(r<0)return leo_graphics_failed((uint32_t)-r,leo_watch_kick,limit,0)-1;
 if(!r)return late?leo_graphics_failed(9,leo_watch_kick,limit,0)-1:0;
 leo_show3_at=mach_absolute_time();leo_show3_number=number;++leo_show3_count;
 leo_show3_panel[5]=leo_show3_at-leo_watch_kick;(absolutetime_to_nanoseconds)(leo_show3_panel[5],&leo_show3_panel[5]);
 leo_show3_panel[6]=leo_ppp_now(0)-leo_show3_panel_begin;
 boolean_t e=ml_set_interrupts_enabled(FALSE);
 (void)leo_frame_profile_record(&leo_frame_profile,3,leo_show3_panel,leo_frame_yields);leo_frame_yields=0;
 ml_set_interrupts_enabled(e);
 return 1;
}
/* While the scaler works, too: the done of the picture before is taken when it comes. */
static void leo_show3_pause(void *c){(void)c;(void)ios6leo_show3_poll();ios6leo_display_pause();}

/* 1 = *output holds the picture and the staging buffer is free again */
int ios6leo_show3_scale(unsigned slot,uint32_t format,const uint8_t **output)
{
 LeoPPPIO io={0,leo_ppp_read,leo_ppp_write,leo_ppp_fence,leo_ppp_now,leo_ppp_alive,leo_show3_pause,leo_wait_burst,0};
 int out=-1;unsigned looks=0;
 leo_show3_begin=leo_ppp_now(0);
 if(!ios6leo_show3_ready())return leo_graphics_failed(1,0,0,0);
 ++leo_obs_attempts;
 for(;;){
  if(ios6leo_show3_poll()<0)return 0;
  for(int i=0;i<3&&out<0;i++)if(i!=leo_out_front&&!leo_out_need[i])out=i;
  if(out>=0)break;
  if(leo_ppp_now(0)-leo_show3_begin>=100000000ULL)return leo_graphics_failed(9,0,0,looks);
  if(!looks++)++leo_watch_n[WATCH_OUT_WAITS];
  ios6leo_display_pause();
 }
 uint64_t waited=leo_ppp_now(0)-leo_show3_begin;
 if(waited/1000U>leo_watch_n[WATCH_OUT_LONGEST])leo_watch_n[WATCH_OUT_LONGEST]=(uint32_t)(waited/1000U);
 if(!ios6leo_ppp_scale3(slot,(unsigned)out,format,&io,output))return leo_graphics_failed(4,0,0,0);
 ios6leo_ppp_last_timing(leo_show3_now);leo_show3_now[3]=0;leo_show3_now[4]=waited;
 return 1;
}
/* 1 = the picture before is on the panel (or there was none). Not later than 100 ms after its kick.
 * Its done may end the refresh that ran at the kick. Without waiting for the next start as well, the picture could be
 * replaced before the panel read it once. If that bit never comes: one refresh after the done is enough. */
int ios6leo_show3_wait(void)
{
 unsigned burst=0;
 while(leo_refresh_pending){
  int r=ios6leo_show3_poll();if(r<0)return 0;
  if(!r&&++burst>=leo_wait_burst){burst=0;ios6leo_display_pause();}
 }
 if(ios6leo_show3_poll()<0)return 0;                                   /* a second done may be there already */
 while(leo_show3_count&&leo_out_front>=0&&!leo_watch_read&&leo_watch_us(leo_show3_at)<17000U){
  ios6leo_display_pause();if(ios6leo_show3_poll()<0)return 0;
 }
 return 1;
}
int ios6leo_show3_kick(const uint8_t *pixels)
{
 if(leo_refresh_pending)return 0;
 boolean_t e=ml_set_interrupts_enabled(FALSE);
 uint32_t phase=0;
 if(leo_fatal_active||leo_graphics_faulted)phase=5;
 else if(!leo_bind_scanout(pixels,1)||!leo_dma_ok()){leo_graphics_faulted=1;phase=5;}
 else{leo_sync();if(!leo_mdp_ack_done()){leo_graphics_faulted=1;phase=6;}}
 if(!phase){
  leo_write(0x44,0U);leo_sync();leo_refresh_pending=1;
  leo_watch_kicked(ios6leo_ppp_output_index(pixels));
  ++leo_obs_graphics_kicks;
  for(unsigned i=0;i<7;i++)leo_show3_panel[i]=leo_show3_now[i];
  leo_show3_panel_begin=leo_show3_begin;
 }
 ml_set_interrupts_enabled(e);
 return phase?leo_graphics_failed(phase,0,0,0):1;
}
