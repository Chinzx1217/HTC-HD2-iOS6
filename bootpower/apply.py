r"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]
Power key alone = phone off: held 5 s while the phone starts, 10 s at any time later, also with iOS frozen
(boot argument leo_boot_off=1; default 0 = as before).
Without a word: check only. Refuses while out\BUILD.lock exists; `my-lock` = the lock is yours. Places are found by
their text; "NO SINGLE MATCH" names a place another patch changed, nothing is written then. Undo puts the old text back.
Changes pexpert\arm\pe_qsd8250_leo.c and IOS7LeoSDCC2.cpp, plus one new file pexpert\arm\leo_boot_off.h."""
import os
import sys

H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(H)
X = W + r'\xnu-hd2\xnu'
PE = X + r'\pexpert\arm\pe_qsd8250_leo.c'
SD = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS7LeoSDCC2.cpp'
NEW, SRC = X + r'\pexpert\arm\leo_boot_off.h', H + r'\kernel\leo_boot_off.h'

CODE = r'''/* Power key alone = off (leo_boot_off=1): 5 s during the start, 10 s later. Runs in
 * the timer interrupt beside volume-down, with its own look at the keys, so neither
 * can hold up the other. No lock, no thread, no driver, no iOS is needed. During the
 * start squares at the bottom: the first at once, one more per second. */
#include "leo_boot_off.h"
volatile unsigned int leo_card_writing,leo_card_writes; /* sector on its way to the card, sectors so far (IOS7LeoSDCC2.cpp) */
static unsigned int leo_continuation_active; /* defined below */
static vm_offset_t leo_off_gpio,leo_off_smem,leo_off_csr;
static struct leo_boot_off leo_off;
static unsigned int leo_off_shown,leo_off_kick;
static unsigned int leo_boot_matrix(unsigned int column,unsigned int row)
{
 volatile uint32_t *out=(volatile uint32_t *)(leo_keys_gpio+0xc00U);
 volatile uint32_t *oe=(volatile uint32_t *)(leo_keys_gpio+0xc08U);
 unsigned int i,idle,in;uint64_t begin;
 if((*oe&0x7038000U)!=0x38000U)*oe=(*oe&~0x7038000U)|0x38000U;
 idle=*out|0x38000U;
 *out=idle&~(1U<<(column-16U));leo_sync();
 begin=Leo_get_timebase();
 for(i=0;i<20000U && Leo_get_timebase()-begin<3U;i++){}
 in=*(volatile uint32_t *)(leo_keys_gpio+0xc20U);
 *out=idle;leo_sync();
 return (in&(1U<<(row-16U)))?0U:1U;
}
static void leo_boot_off_draw(unsigned int squares,uint32_t color)
{
 unsigned int n,x,y;
 for(n=0;n<5U;n++)for(y=0;y<20U;y++)for(x=0;x<20U;x++)
  leo_pixels[(772U+y)*480U+150U+n*40U+x]=n<squares?color:0xff000000U;
}
static void leo_boot_off_wait(uint32_t ticks)
{uint64_t begin=Leo_get_timebase();while(Leo_get_timebase()-begin<ticks){}}
/* The command of the power-off slider (PCOM_POWER_DOWN), without its lock: a driver
 * may hang with it. A command under way is given one second to finish. */
static void leo_boot_off_now(int draw)
{
 volatile uint32_t *box=(volatile uint32_t *)leo_off_smem;
 extern void ios6leo_motor_kill(void);extern void ios6leo_torch_kill(void);extern void ios6leo_lastlog_end(uint32_t);
 unsigned int tries;uint64_t begin;
 (void)ml_set_interrupts_enabled(FALSE);
 ios6leo_motor_kill();ios6leo_torch_kill();ios6leo_lastlog_end(0x10aU);
 for(tries=0;;tries++){
  begin=Leo_get_timebase();
  while((box[5]!=1U||box[0]>1U)&&Leo_get_timebase()-begin<32768U){}
  box[2]=0;box[3]=0;leo_sync();box[0]=10U;leo_sync();
  *(volatile uint32_t *)(leo_off_csr+0x418U)=1U;leo_sync();
  leo_boot_off_wait(65536U);
  /* Still on: red squares = the modem refuses (cable?), it is asked again. */
  if(draw&&tries==1U){leo_boot_off_draw(5U,0xffff0000U);leo_write(0x44,0U);leo_sync();}
 }
}
static void leo_boot_off_tick(unsigned int ticks)
{
 static unsigned int last,busy,busyAt,due,dueAt,quietAt,writes;
 unsigned int raw,step;int draw;
 if(!leo_off_gpio || (unsigned int)(ticks-last)<(leo_graphics_owner?1638U:262U))return; /* 50 ms, during the start 8 ms */
 /* Not into a running scan of the button driver; one that lasts a second hangs. */
 if(!leo_boot_keys_busy)busy=0;
 else if(!busy){busy=1;busyAt=ticks;return;}
 else if((unsigned int)(ticks-busyAt)<LEO_OFF_SECOND)return;
 last=ticks;
 draw=!leo_graphics_owner && !leo_fatal_active && leo_continuation_active && leo_pixels && leo_mdp && leo_bgra_active;
 raw=(*(volatile uint32_t *)(leo_off_gpio+0x858U)&(1U<<26))?0U:1U;
 if(leo_boot_matrix(32U,40U))raw|=2U;
 step=leo_boot_off_step(&leo_off,ticks,raw,leo_graphics_owner?10U:5U);
 /* Home + Power belongs to the 10 s restart: with Home down the time starts anew. */
 if(step && leo_boot_matrix(31U,41U)){leo_off.since=ticks;step=1;}
 if(draw){
  unsigned int squares=step>5U?5U:step;
  /* Also again when the log or the logo was painted over them. */
  if(squares!=leo_off_shown || (squares && leo_pixels[772U*480U+150U]!=0xffffffffU)){
   leo_boot_off_draw(squares,0xffffffffU);leo_off_shown=squares;leo_off_kick=2;
  }
  if(leo_off_kick && leo_ack_refresh()){leo_refresh();--leo_off_kick;}
 }
 if(step<6U){due=0;return;}
 /* A save under way may finish: off after a quarter second without a card write, or after three seconds. */
 if(!due){due=1;dueAt=ticks;quietAt=ticks-LEO_OFF_SECOND;writes=leo_card_writes;}
 if(leo_card_writing || writes!=leo_card_writes){writes=leo_card_writes;quietAt=ticks;}
 if((unsigned int)(ticks-quietAt)<8192U && (unsigned int)(ticks-dueAt)<3U*LEO_OFF_SECOND)return;
 leo_boot_off_now(draw);
}
static void leo_boot_off_init(void)
{
 int on=0;(void)PE_parse_boot_argn("leo_boot_off",&on,sizeof(on));
 if(on!=1||!leo_keys_gpio)return;
 leo_off_smem=ml_io_map(0x00100000U,0x1000U);leo_off_csr=ml_io_map(0xac100000U,0x1000U);
 if(leo_off_smem&&leo_off_csr)leo_off_gpio=ml_io_map(0xa9000000U,0x1000U);
 if(leo_off_gpio)*(volatile uint32_t *)(leo_off_gpio+0x828U)&=~(1U<<26); /* GPIO94 is an input, as the button driver sets it */
}
'''
STATE = 'void ios6leo_boot_keys_state(unsigned int out[2])'
TICK = ' {extern void ios6leo_lastlog_tick(unsigned int);ios6leo_lastlog_tick(ticks);}\n'
KEYS = 'if(keys)leo_keys_gpio=ml_io_map(0xa9100000U,0x1000U);}\n'
MARK = '''extern "C" volatile unsigned int leo_card_writing,leo_card_writes; /* leo_boot_off waits for a save under way */
static int leo_sd_write_marked(struct leo_sd_card *c,uint64_t sector,const uint8_t *bytes)
{leo_card_writing=1;int r=leo_sd_write_sector(c,sector,bytes);++leo_card_writes;leo_card_writing=0;return r;}
#define leo_sd_write_sector leo_sd_write_marked
'''
FIRST = 'int IOS7LeoSDCC2::writeLog(ios7leo_sd_log_capability *cap,uint32_t logical,const uint8_t bytes[512])\n'
EDITS = [
    (PE, STATE, CODE + STATE),
    (PE, TICK, TICK + ' leo_boot_off_tick(ticks);\n'),
    (PE, KEYS, KEYS + ' leo_boot_off_init();\n'),
    (SD, FIRST, MARK + FIRST),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def write(p, t):
    with open(p, 'wb') as f:
        f.write(t)


def build(undo=False, texts=None):
    texts, bad = dict(texts or {p: read(p) for p in (PE, SD)}), 0
    for p, old, new in reversed(EDITS) if undo else EDITS:
        t = texts[p]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', t.count(a), os.path.basename(p), repr(old[:70]))
            bad = 1
            continue
        texts[p] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    word = args[0] if args else 'check'
    if word not in ('check', 'write', 'undo', 'out') or (word == 'out') != (len(args) == 2 and args[1] != 'my-lock'):
        sys.exit(__doc__)
    undo = word == 'undo'
    if os.path.exists(NEW) != undo:
        sys.exit('NOTHING WRITTEN: the new file is ' + ('not ' if undo else 'already ') + 'in the tree')
    texts = build(undo)
    print('all %d places found; 2 files change, 1 new file' % len(EDITS))
    if word == 'out':
        os.makedirs(args[1], exist_ok=True)
        for p, t in texts.items():
            write(os.path.join(args[1], os.path.basename(p)), t)
        write(os.path.join(args[1], 'leo_boot_off.h'), read(SRC))
    elif word in ('write', 'undo'):
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        if undo:
            os.remove(NEW)
        else:
            write(NEW, read(SRC))
        for p, t in texts.items():
            write(p, t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
