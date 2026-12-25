/* "fps late 1": the address of the next picture is written between two refreshes. Part of pe_qsd8250_leo.c, only for "fps async 2".
 * As before the thread decides when a picture may follow. Only the last step changes: the address waits in leo_late_pa and the display's
 * done interrupt writes it when the running refresh has been read to its end. The interrupt works once per picture and switches itself off;
 * it leaves the done bit alone, so all books (which output is free, which picture is on the panel) go on as before.
 * If the interrupt does not come, the thread writes the address when it sees the done bit. */
static void leo_late_end(void)                                         /* masked: nothing waits any more */
{leo_late_pa=0;leo_write(0x20,0U);leo_sync();Leo_mdp_irq(0);}
static void leo_late_drop(void)                                        /* masked: somebody writes another address himself */
{if(leo_late_pa)leo_late_end();}
/* The done bit is set. 1 = go on as usual (the address is written, or none waited). 0 = the next refresh had begun already: the panel
 * may still read the old picture once more, so this done is taken away and the one after it counts. */
static int leo_late_give(uint32_t status,int interrupt)
{
 if(!leo_late_pa)return 1;
 int r=1;boolean_t e=ml_set_interrupts_enabled(FALSE);
 const uint32_t pa=leo_late_pa;
 if(pa){
  leo_write(0x90008,pa);leo_sync();
  status|=leo_read(0x24);
  leo_late_end();
  ++leo_late_n[interrupt?LATE_BY_IRQ:LATE_BY_THREAD];
  if(leo_late_inside&&(status&LEO_START_BIT)){                          /* only when it was sure that no start was still to come */
   ++leo_late_n[LATE_MISSED];
   leo_write(0x28,LEO_DONE_BIT|LEO_START_BIT);leo_sync();
   leo_watch_started=0;leo_late_in=1;r=0;
  }
 }
 ml_set_interrupts_enabled(e);return r;
}
/* masked, instead of leo_bind_scanout(pixels,1). The first picture, and every one while START commands are given, goes the usual way. */
static int leo_late_arm(const uint8_t *pixels)
{
 const uint32_t now=leo_read(0x90008),pa=ios6leo_ppp_scanout_address(pixels);
 if(!leo_late_on||leo_panel_start||leo_late_pa||!leo_scanout_physical||now!=leo_scanout_physical||pa==now)return leo_bind_scanout(pixels,1);
 if(!pa||leo_fatal_active)return 0;
 leo_late_see(leo_read(0x24));
 leo_late_inside=leo_late_in;leo_late_old=now;leo_late_pa=pa;
 leo_scanout_physical=pa;leo_scanout_pixels=(const volatile uint32_t *)pixels;return 1;
}
static void leo_late_go(void)                                          /* masked, the old done bit is cleared */
{
 if(!leo_late_pa)return;
 ++leo_late_n[LATE_ARMED];
 leo_write(0x20,LEO_DONE_BIT);leo_sync();Leo_mdp_irq(1);
}
/* From Leo_handle_interrupt, which has switched the interrupt off already. */
void ios6leo_late_irq(void)
{
 if(!leo_mdp)return;
 const uint32_t status=leo_read(0x24);
 if(!leo_late_pa||!(status&LEO_DONE_BIT)){++leo_late_n[LATE_STRAY];leo_write(0x20,0U);leo_sync();return;} /* a waiting address is left to the thread */
 (void)leo_late_give(status,1);
}
/* on < 0 only asks. A picture that waits is still shown. */
int ios6leo_panel_late(int on,uint32_t out[LATE_END])
{
 boolean_t e=ml_set_interrupts_enabled(FALSE);
 if(on>=0){if(on)leo_late_ever=1;leo_late_on=on!=0;}
 const int r=leo_late_on;
 for(unsigned i=0;out&&i<LATE_END;i++)out[i]=leo_late_n[i];
 ml_set_interrupts_enabled(e);return r;
}
