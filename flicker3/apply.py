"""apply.py [check | write [my-lock] | undo [my-lock]]   second repair for the flicker of "fps async 2" (Faster Picture).
ONLY if the phone test W\\flicker2\\PHONE-TEST.txt shows that SMI (fps smi 1) is not enough. Goes on a tree with show3 + panel-start + flicker2.
Undo this one before flicker2, panel-start or show3.

Idea: today the address of the new picture is written in the middle of a refresh nearly every time. HTC's driver does that too, so the panel
should take it at the next start only; if it does not always, the picture is split for one refresh. With this patch the display's done
interrupt (number 19, INT_MDP in HTC's irqs.h) writes it in the gap between two refreshes. No waiting is added, so the frame rate stays.
Off by default:
  serial "fps late 1" / "fps late 0"   on / off at once, also while pictures come; only used in mode 2
  boot argument leo_late=1             on from the start
"fps" shows one more line, "picture address". Off, no interrupt but the timer's is ever enabled and the panel registers get what they get today."""
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
sys.path.insert(0, W + r'\show3')
import apply as show3  # noqa: E402

PE, SER = show3.PE, show3.SER
ARM = show3.X + r'\pexpert\arm'
WATCH, PANEL, TIMER, LATE = ARM + r'\leo_show3_watch.h', ARM + r'\leo_show3_panel.h', ARM + r'\leo_qsd8250_timer.c', ARM + r'\leo_late.h'
EDITS = [
    # ---- panel
    (PE, 'static uint64_t leo_panel_begin;\n', '''static uint64_t leo_panel_begin;
/* leo_late.h, "fps late": an address that waits for the end of the refresh; the one the panel still has */
static volatile uint32_t leo_late_pa,leo_late_old;
static volatile int leo_late_on,leo_late_ever;
static int leo_late_in,leo_late_inside;                                /* a refresh is running: now / when the address began to wait */
enum { LATE_ARMED, LATE_BY_IRQ, LATE_BY_THREAD, LATE_MISSED, LATE_STRAY, LATE_END };
static uint32_t leo_late_n[LATE_END];
static int leo_late_give(uint32_t status,int interrupt);
static void leo_late_drop(void);
extern void Leo_mdp_irq(int on);
'''),
    (PE, ' leo_write(0x28,1U<<14);leo_sync();leo_refresh_pending=0;return 1;\n',
     ' if(!leo_late_give(done,0))return 0;\n leo_write(0x28,1U<<14);leo_sync();leo_refresh_pending=0;return 1;\n'),
    (PE, ' if(leo_fatal_active){leo_scanout_physical=0;', ' if(leo_fatal_active){leo_late_pa=0;leo_scanout_physical=0;'),
    (PE, ' leo_write(0x90008,pa);leo_sync();\n if(leo_read(0x90008)!=pa)', ' leo_late_drop();\n leo_write(0x90008,pa);leo_sync();\n if(leo_read(0x90008)!=pa)'),
    (PE, 'static int leo_dma_ok(void)\n', '''static int leo_late_address_ok(void)
{
 if(!leo_late_ever)return leo_read(0x90008)==leo_active_framebuffer();
 boolean_t e=ml_set_interrupts_enabled(FALSE);                          /* the interrupt changes both */
 const int ok=leo_read(0x90008)==(leo_late_pa?leo_late_old:leo_active_framebuffer());
 ml_set_interrupts_enabled(e);return ok;
}
static int leo_dma_ok(void)
'''),
    (PE, '  leo_read(0x90008)==leo_active_framebuffer() && ', '  leo_late_address_ok() && '),
    (PE, '/* interrupts masked, the address is written */\n', '#include "leo_late.h"\n/* interrupts masked, the address is written */\n'),
    (PE, '  leo_watch_status(status,1);leo_panel_check(status);\n  if(status&(1U<<14)){\n',
     '  leo_watch_status(status,1);leo_panel_check(status);\n  if((status&(1U<<14))&&leo_late_give(status,0)){\n'),
    (PE, '   if(!leo_mdp_ack_done()){leo_graphics_faulted=1;result=-12;}\n', '   (void)leo_late_give(status,0);\n   if(!leo_mdp_ack_done()){leo_graphics_faulted=1;result=-12;}\n'),
    (WATCH, '/* The three below: interrupts masked by the caller. */\n', '''/* Is a refresh running? Start and done in one look: the start is the later one if the look before was a moment ago, else unknown. */
static void leo_late_see(uint32_t status)
{
 if(status&LEO_START_BIT)leo_late_in=!(status&LEO_DONE_BIT)||leo_watch_us(leo_watch_look)<8000U;
 else if(status&LEO_DONE_BIT)leo_late_in=0;
}
/* The three below: interrupts masked by the caller. */
'''),
    (WATCH, ' leo_case_look(status);\n', ' leo_late_see(status);\n leo_case_look(status);\n'),
    (PANEL, 'void ios6leo_show3_watch(void){leo_watch=1;}\n',
     'void ios6leo_show3_watch(void)\n{int late=0;leo_watch=1;(void)PE_parse_boot_argn("leo_late",&late,sizeof(late));if(late==1)(void)ios6leo_panel_late(1,0);}\n'),
    (PANEL, ' else if(!leo_bind_scanout(pixels,1)||!leo_dma_ok())', ' else if(!leo_late_arm(pixels)||!leo_dma_ok())'),
    (PANEL, '  leo_panel_new_picture();leo_refresh_pending=1;\n', '  leo_late_go();leo_panel_new_picture();leo_refresh_pending=1;\n'),
    # ---- the interrupt
    (TIMER, '#define VIC_SELECT0 0x000U\n', '#define MDP_IRQ 19U /* INT_MDP, HTC irqs.h: level, active high. Only "fps late 1" enables it. */\n#define MDP_MASK (1U<<MDP_IRQ)\n#define VIC_SELECT0 0x000U\n'),
    (TIMER, 'extern void ios7leo_timer_observe(', 'extern void ios6leo_late_irq(void);\nextern void ios7leo_timer_observe('),
    (TIMER, 'void Leo_handle_interrupt(void *context)\n{\n', '''/* IRQs masked by the caller. */
void Leo_mdp_irq(int on)
{
    if(!controller_ready) return;
    if(on) write_reg(vic,VIC_CLEAR0,MDP_MASK);
    write_reg(vic,on?VIC_ENSET0:VIC_ENCLEAR0,MDP_MASK);
    drain();
}

void Leo_handle_interrupt(void *context)
{
'''),
    (TIMER, '        if(vector!=LEO_GPT_IRQ)\n', '''        if(vector==MDP_IRQ) { /* once per picture: off first, so it can never storm */
            write_reg(vic,VIC_ENCLEAR0,MDP_MASK);
            write_reg(vic,VIC_CLEAR0,MDP_MASK);
            drain();
            ios6leo_late_irq();
            continue;
        }
        if(vector!=LEO_GPT_IRQ)
'''),
    # ---- serial
    (SER, 'int ios6leo_async_present(int on);\n', 'int ios6leo_async_present(int on);\nint ios6leo_panel_late(int on,uint32_t out[5]);\n'),
    (SER, '  if(word(rest,"start",&mode)){while(*mode==\' \')mode++;\n', '''  if(word(rest,"late",&mode)){while(*mode==' ')mode++;
   if(*mode=='0'||*mode=='1')(void)ios6leo_panel_late(*mode-'0',0);
   else usb_printf("usage: fps late 0|1 (1: mode 2 changes the picture between two refreshes)\\n");
  }
  if(word(rest,"start",&mode)){while(*mode==' ')mode++;
'''),
    (SER, '  uint32_t a[16],b[16],w[4];LeoFrameProfile p,q;\n', '''  {uint32_t l[5];const int late=ios6leo_panel_late(-1,l);
   usb_printf("picture address: %s; waited %u, written by the interrupt %u, by the thread %u, too late for the gap %u, stray interrupts %u\\n",
    late?"between two refreshes (fps late 1)":"at once (fps late 0)",l[0],l[1],l[2],l[3],l[4]);}
  uint32_t a[16],b[16],w[4];LeoFrameProfile p,q;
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
    there = os.path.exists(LATE)
    if there != (mode == 'undo'):
        sys.exit('NOTHING WRITTEN: it is %s in the tree' % ('already' if there else 'not'))
    text = build(mode == 'undo')
    print('%d files, all %d places found' % (len(text), len(EDITS)))
    if mode == 'check':
        return
    if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    if mode == 'write':
        with open(H + r'\leo_late.h', 'rb') as i:
            text[LATE] = i.read()
    for f, t in text.items():
        with open(f, 'wb') as o:
            o.write(t)
    if mode == 'undo':
        os.remove(LATE)
    print({'write': 'WRITTEN', 'undo': 'UNDONE'}[mode])


if __name__ == '__main__':
    main()
