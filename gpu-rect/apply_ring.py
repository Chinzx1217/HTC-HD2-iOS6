"""The ring step after the first run on the phone: no opcode 0x5f, several small tests in one run.
usage: apply_ring.py [--write]"""
import os
import sys
P = (os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM'
     r'\AppleARMPlatform\IOS6LeoGPU.cpp')
t = open(P, encoding='utf-8', newline='').read()
crlf = '\r\n' in t
t = t.replace('\r\n', '\n')


def sub(old, new):
    global t
    assert t.count(old) == 1, (t.count(old), old[:70])
    t = t.replace(old, new)


sub('''OP_WAIT_REG_EQ=0x52,
       OP_PROTECTED_MODE=0x5f };
''', '''OP_WAIT_REG_EQ=0x52,
       OP_REG_TO_MEM=0x3e, OP_INDIRECT=0x37 };
/* Our microcode is the version without register protection: there is no opcode 0x5f in its table. An opcode that is
 * not in the table sets bit 24 of CP_INT_STATUS and the engine then loops until it is reset. */
enum { CP_ERRORS=0x0f800000 }; /* T0 packet in a list, opcode, protection, reserved bit, list */
''')
sub('R_ME_RAM_WADDR=0x1f8, R_ME_RAM_DATA=0x1fa,', 'R_ME_RAM_WADDR=0x1f8, R_ME_RAM_RADDR=0x1f9, R_ME_RAM_DATA=0x1fa,\n R_SCRATCH0=0x578,')
sub('''lastStatus=IDLE_STATUS;IOLog("IOS6LEO GPU %s done in about %u ms, %u ring words\\n",what,ms,(unsigned)wptr);return true;}
''', '''uint32_t e=rd(R_CP_INT_STATUS);
   if(e&CP_ERRORS)break;
   lastStatus=IDLE_STATUS;IOLog("IOS6LEO GPU %s done in about %u ms, %u ring words, cp-int=%08x\\n",what,ms,(unsigned)wptr,(unsigned)e);return true;}
  if(rd(R_CP_INT_STATUS)&CP_ERRORS)break; /* it will not go on from here */
''')
sub('''static int reset_core(void)
{
''', '''static int reset_core(void)
{
 wr(R_ME_CNTL,0x10000000);             /* the engine must not run while it is reset */
''')
sub('static int start_ring(void)\n', 'static int load_ring(void)\n')
sub('out(0x80000180);out(1);out(0);out(0);out(0x200001f2);out(0);out(0);\n',
    'out(0x80000180);out(1);out(0);out(0);out(0);out(0);out(0); /* no register protection, see CP_ERRORS */\n')
sub(''' if(!submit("ring start"))return -40;
 pkt3(OP_PROTECTED_MODE,1);out(0);
 pkt3(OP_MEM_WRITE,2);out(blockPA+OFF_FENCE);out(0x4c454f31);
 if(!submit("memory write"))return -41;
 return wait_fence(OFF_FENCE,0x4c454f31)?0:-42;
}
''', ''' return submit("ring start")?0:-40;
}
/* Only after a failure: does the microcode memory hold what was written? */
static void check_microcode(void)
{
 uint32_t me=0,pfp=0,first=0,got=0;
 wr(R_ME_CNTL,0x10000000);
 wr(R_ME_RAM_RADDR,0);
 for(uint32_t i=1;i<sizeof(leo_yamato_pm4)/4U;i++){uint32_t v=rd(R_ME_RAM_DATA);if(v!=leo_yamato_pm4[i]&&!me++){first=i;got=v;}}
 wr(R_PFP_ADDR,0);
 for(uint32_t i=1;i<sizeof(leo_yamato_pfp)/4U;i++)if(rd(R_PFP_DATA)!=leo_yamato_pfp[i])pfp++;
 IOLog("IOS6LEO GPU microcode read back: %u pm4 and %u pfp words differ, first pm4 %u = %08x\\n",(unsigned)me,(unsigned)pfp,(unsigned)first,(unsigned)got);
}
/* One small job each, every result printed. After a failure the core is reset and the next one still runs. */
static int start_ring(void)
{
 static const char *const name[5]={"scratch register","memory write","event write","register to memory","command list"};
 int r=load_ring(),first=0;
 if(r){check_microcode();return r;}
 for(uint32_t i=0;i<5U;i++){
  uint32_t at=OFF_FENCE+0x40U*i,want=0x4c454f31U+(i<<8);
  if(i==0){pkt0(R_SCRATCH0,want);}
  else if(i==1){pkt3(OP_MEM_WRITE,2);out(blockPA+at);out(want);}
  else if(i==2){pkt3(OP_EVENT_WRITE,3);out(4);out(blockPA+at);out(want);} /* cache flush, then the value */
  else if(i==3){pkt0(R_SCRATCH0,want);pkt3(OP_REG_TO_MEM,2);out(R_SCRATCH0);out(blockPA+at);}
  else{
   volatile uint32_t *l=(volatile uint32_t *)(blockVA+0x6000);
   l[0]=0xc0010000U|(OP_MEM_WRITE<<8);l[1]=blockPA+at;l[2]=want;barrier();
   pkt3(OP_INDIRECT,2);out(blockPA+0x6000U);out(3);
  }
  bool moved=submit(name[i]),there=false;uint32_t seen;
  if(i==0)seen=rd(R_SCRATCH0),there=seen==want;
  else{if(moved)there=wait_fence(at,want);seen=*(volatile uint32_t *)(blockVA+at);}
  IOLog("IOS6LEO GPU test %u %s: %s value=%08x want=%08x cp-int=%08x rptr=%u wptr=%u\\n",(unsigned)(i+1U),name[i],
   moved&&there?"PASSED":"FAILED",(unsigned)seen,(unsigned)want,(unsigned)rd(R_CP_INT_STATUS),(unsigned)rd(R_RB_RPTR),(unsigned)wptr);
  if(moved&&there)continue;
  if(i!=3U&&!first)first=-41-(int)i;     /* nothing later needs register to memory */
  if(!moved){r=reset_core();if(!r)r=load_ring();if(r){IOLog("IOS6LEO GPU does not start again: %d\\n",r);if(!first)first=r;break;}}
 }
 if(first)check_microcode();
 return first;
}
''')
open(P if '--write' in sys.argv else sys.argv[1], 'w', encoding='utf-8', newline='').write(t.replace('\n', '\r\n') if crlf else t)
print('ok', len(t))
