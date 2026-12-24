"""apply.py [write [my-lock] | undo [my-lock]]   a new picture for the panel without the command MDP_DMA_P_START (0x44).
HTC's driver for this panel (mdp_lcdc.c, lcdc_dma_start) only writes the address: the panel is refreshed all the time by itself.
Default: left out for iOS's pictures; the boot text before them is as it was. As before: serial "fps start 1", until the next start,
or boot argument leo_panel_start=1. If no done comes within 50 ms without it, the command is given after all and stays on;
"fps" shows how often that happened. Goes on a tree with show3. IOS6LeoUSBSerial.cpp is changed in work\\usb-serial, kbuild.ps1 copies it."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, W + r'\show3')
import apply as show3  # noqa: E402

PANEL = show3.X + r'\pexpert\arm\leo_show3_panel.h'
KICK = 'leo_write(0x44,0U);leo_sync();leo_refresh_pending=1;'
EDITS = [
    (show3.PE, 'unsigned int leo_wait_burst = 8;\n', '''unsigned int leo_wait_burst = 8;
/* 1 = every picture gives the panel's DMA a start command; 0 = only the new address, as HTC's driver for this panel does. */
static volatile int leo_panel_start=0;
static volatile uint32_t leo_panel_start_missed;                       /* no done without it: given after all */
static uint64_t leo_panel_begin;
'''),
    (show3.PE, 'static void leo_mdp_first_failure(uint32_t phase,uint64_t begin,', '''/* interrupts masked, the address is written */
static void leo_panel_new_picture(void)
{
 leo_panel_begin=mach_absolute_time();
 if(leo_panel_start){leo_write(0x44,0U);leo_sync();}
}
static void leo_panel_check(uint32_t status)
{
 uint64_t limit=0;
 if(leo_panel_start||(status&(1U<<14)))return;
 (nanoseconds_to_absolutetime)(50000000ULL,&limit);
 if(mach_absolute_time()-leo_panel_begin<limit)return;
 leo_panel_start=1;++leo_panel_start_missed;leo_write(0x44,0U);leo_sync();
}
/* on < 0 only asks. bit 0 the command is given, above: how often it had to come back */
uint32_t ios6leo_panel_start(int on)
{
 boolean_t e=ml_set_interrupts_enabled(FALSE);
 if(on>=0)leo_panel_start=on!=0;
 uint32_t r=(leo_panel_start?1U:0U)|leo_panel_start_missed<<1;
 ml_set_interrupts_enabled(e);return r;
}
static void leo_mdp_first_failure(uint32_t phase,uint64_t begin,'''),
    (show3.PE, '  leo_watch_status(status,1);\n', '  leo_watch_status(status,1);leo_panel_check(status);\n'),
    (show3.PE, KICK, 'leo_panel_new_picture();leo_refresh_pending=1;'),
    (show3.PE, '{int spin=0;(void)PE_parse_boot_argn("leo_wait_spin",&spin,sizeof(spin));if(spin)leo_wait_burst=256;}\n',
     '{int spin=0;(void)PE_parse_boot_argn("leo_wait_spin",&spin,sizeof(spin));if(spin)leo_wait_burst=256;}\n'
     ' {int start=0;(void)PE_parse_boot_argn("leo_panel_start",&start,sizeof(start));leo_panel_start=start!=0;}\n'),
    (PANEL, KICK, 'leo_panel_new_picture();leo_refresh_pending=1;'),
    (show3.SER, 'int ios6leo_show3_stats(uint32_t out[18]);\n', 'int ios6leo_show3_stats(uint32_t out[18]);\nuint32_t ios6leo_panel_start(int on);\n'),
    (show3.SER, '''   else usb_printf("usage: fps async 0|1|2 (2 needs leo_show3=1)\\n");
  }
''', '''   else usb_printf("usage: fps async 0|1|2 (2 needs leo_show3=1)\\n");
  }
  if(word(rest,"start",&mode)){while(*mode==' ')mode++;
   if(*mode=='0'||*mode=='1')(void)ios6leo_panel_start(*mode-'0');
   else usb_printf("usage: fps start 0|1\\n");
  }
  {uint32_t c=ios6leo_panel_start(-1);usb_printf("panel start command: %s, had to come back %u times\\n",(c&1U)?"given":"left out",(unsigned)(c>>1));}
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
    with open(show3.PE, 'rb') as i:
        there = b'leo_panel_new_picture' in i.read()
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
