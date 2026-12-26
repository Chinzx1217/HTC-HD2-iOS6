"""apply_retry.py [at DIR] [check | write [my-lock] | undo [my-lock]]   Wi-Fi: a stall of the worker is not a fault, and a retry starts with an
empty controller. Independent of apply.py, before or after it.

Phone log 12: the first retry gave up reading a block while the controller said "data available, buffer full, transfer ended" (STATUS 0022a540):
the only place that ends a read there is the clock (more than 1 s since the start), so the thread had not run for that long. The words left in the
buffer were never taken out, and from then on every data read failed (hung with -2, then overrun with -7) while commands without data worked.
Phone logs 9 and 10: seven firmware loads failed at places that are never the same, most of them on a four-byte register read that the chip
left without data (STATUS 00000048, data timeout). One such miss in 6000 to 23000 transfers threw the whole start of the radio away.
Boot argument leo_wifi_stall, default 0 = as before:
  1  a gap of more than 100 ms between two looks at the clock counts as 100 ms for the driver's time limits (a dead chip is still given up);
     a register or memory transfer that broke off is done again, up to three times, after an SDIO abort for that function; packets are not;
     after a broken transfer, and when the controller is switched on, the receive buffer is read until it says empty (at most 64 words)
The log counts all of it. Nothing is reset, no clock or voltage is touched."""
import sys

sys.dont_write_bytecode = True
import apply  # noqa: E402

apply.__doc__ = __doc__
H, C, K = apply.H, apply.C, apply.K
apply.EDITS = [
    (H, ' uint32_t short_wait; /* 1: delay_us(cookie,0) waits longer than 3 clocks of 25 MHz without a clock; used after register writes */\n',
     ' uint32_t short_wait; /* 1: delay_us(cookie,0) waits longer than 3 clocks of 25 MHz without a clock; used after register writes */\n'
     ' uint32_t *drained; /* leo_wifi_stall=1: empty the receive buffer; [0] times, [1] words, [2] times it was not empty afterwards,\n'
     '                     [3] transfers done again */\n'),
    (C, 'static int delay(struct probe *p,uint32_t us){return p->io->delay_us(p->io->cookie,us)?0:-11;}\n',
     'static int delay(struct probe *p,uint32_t us){return p->io->delay_us(p->io->cookie,us)?0:-11;}\n'
     '/* MCISTATUS bit 19 RXFIFOEMPTY; the buffer has 16 words. DATACTRL is 0 here. */\n'
     'static void drain(struct probe *p){\n'
     ' unsigned n=0;if(!p->io->drained||(rd(p,0x34)&B(19)))return;\n'
     ' ++p->io->drained[0];while(n<64U&&!(rd(p,0x34)&B(19))){(void)rd(p,0x80);++n;}\n'
     ' p->io->drained[1]+=n;if(!(rd(p,0x34)&B(19)))++p->io->drained[2];\n}\n'),
    (C, 'static int bp_word(struct probe *p,uint32_t address,uint32_t *word){\n', 'static int bp_word_once(struct probe *p,uint32_t address,uint32_t *word){\n'),
    (C, 'static int chip(struct probe *p){\n',
     '/* Same place, same value: may be repeated. CMD52 still works after a broken data transfer; CCCR 6 = abort for this function. */\n'
     'static int again(struct probe *p,int e,unsigned tries){\n'
     ' if(!p->io->drained||tries>=3U||(e!=-2&&e!=-7&&e!=-9)||put(p,0,6,1))return 0;\n'
     ' ++p->io->drained[3];return !delay(p,1000);\n}\n'
     'static int bp_word(struct probe *p,uint32_t address,uint32_t *word){\n'
     ' unsigned n=0;int e;while((e=bp_word_once(p,address,word))!=0&&again(p,e,n))++n;return e;\n}\n'
     'static int chip(struct probe *p){\n'),
    (C, 'static int runtime_transfer(struct probe *p,uint32_t address,uint8_t *bytes,uint32_t count,int write,int memory){\n',
     'static int runtime_transfer_once(struct probe *p,uint32_t address,uint8_t *bytes,uint32_t count,int write,int memory){\n'),
    (C, 'static int runtime_word(struct probe *p,uint32_t base,uint32_t off,uint32_t *word,int write){\n',
     'static int runtime_transfer(struct probe *p,uint32_t address,uint8_t *bytes,uint32_t count,int write,int memory){\n'
     ' unsigned n=0;int e;while((e=runtime_transfer_once(p,address,bytes,count,write,memory))!=0&&memory!=2&&again(p,e,n))++n;return e;\n}\n'
     'static int runtime_word(struct probe *p,uint32_t base,uint32_t off,uint32_t *word,int write){\n'),
    (C, 'e=wr(p,0x2c,0);p->inventory_active=active;return r?r:e;}\n',
     'e=wr(p,0x2c,0);p->inventory_active=active;if(r)drain(p);return r?r:e;}\n'),
    (C, 'stop=wr(p,0x2c,0);p->runtime_active=active;}\n if(stop&&!p->r->runtime.cleanup_result)p->r->runtime.cleanup_result=stop;\n if(!e)e=stop;\n if(e)p->runtime_window_valid=0;\n return e;\n}\n',
     'stop=wr(p,0x2c,0);p->runtime_active=active;}\n if(e)drain(p);\n if(stop&&!p->r->runtime.cleanup_result)p->r->runtime.cleanup_result=stop;\n if(!e)e=stop;\n if(e)p->runtime_window_valid=0;\n return e;\n}\n'),
    (C, ' if((r=wr(&p,0,3)))goto out;if((r=delay(&p,1000)))goto out;\n',
     ' if((r=wr(&p,0,3)))goto out;if((r=delay(&p,1000)))goto out;\n drain(&p);\n'),
    (K, ' static uint32_t read(void *p,unsigned off){\n',
     ' /* The clock for the driver\'s time limits, leo_wifi_stall=1: time in which this thread did not run is not the chip\'s fault. */\n'
     ' uint64_t radioLast,radioLost;uint32_t drained[4];\n'
     ' static uint64_t radioNow(void *p){\n'
     '  IOS6LeoWiFiController *s=(IOS6LeoWiFiController*)p;uint64_t t=now(p);\n'
     '  if(s->radioLast&&t-s->radioLast>100000000ULL)s->radioLost+=t-s->radioLast-100000000ULL;\n'
     '  s->radioLast=t;return t-s->radioLost;\n }\n'
     ' static uint32_t read(void *p,unsigned off){\n'),
    (K, '  leo_wifi_io io={this,read,write,now,delay,rpc,shutdown,gate,irq,3000000U,fast==1||fast==2?1U:0U};\n',
     '  leo_wifi_io io={this,read,write,now,delay,rpc,shutdown,gate,irq,3000000U,fast==1||fast==2?1U:0U};\n'
     '  int stall=0;(void)PE_parse_boot_argn("leo_wifi_stall",&stall,sizeof(stall));if(stall==1){io.now_ns=radioNow;io.drained=drained;}\n'),
    (K, '    IOLog("BOOTWIFI radio fault %d, network is joined again in %u s\\n",lastFault,wait);\n',
     '    IOLog("BOOTWIFI radio fault %d, network is joined again in %u s\\n",lastFault,wait);\n'
     '    IOLog("BOOTWIFI stalls left out %u ms, buffer emptied %u times, %u words, %u times without success, transfers done again %u\\n",(unsigned)(radioLost/1000000ULL),(unsigned)drained[0],(unsigned)drained[1],(unsigned)drained[2],(unsigned)drained[3]);\n'),
    (K, '  bzero(&shortLinks,sizeof(shortLinks));\n',
     '  bzero(&shortLinks,sizeof(shortLinks));radioLast=radioLost=0;drained[0]=drained[1]=drained[2]=drained[3]=0;\n'),
]

if __name__ == '__main__':
    apply.main()
