"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   I2C steps that must not be interrupted. No argument = only look.
Boot argument leo_bus_tight=1, default 0 = the bus is driven exactly as before. The four new numbers of the bus-clear line are always there.

PROVEN by the phone logs and by reading HTC's i2c-msm.c (htcleo 2.6.32) next to ours
 - phone-gl-9, 11:34:35: both faults came in touch reads (sent=2b2b2b2b). First: SDA low, SCL high, bus active, our controller not master
   (bus=05012100). Next read: SCL low (05029b01), two clears did not help, the restart of the panel did. So there the panel held the line.
 - HTC writes the "last byte" word with interrupts off, in the interrupt of the second-last byte. Same for the check of SCL and the write
   after it. We do it from a thread that can be stopped at any point.
 - HTC reads bytes that come after the last one ("Stop requests are sometimes ignored"); we do not. HTC empties a busy controller
   only while its pins are switched away; recover() writes 0x2ff onto the live bus. HTC keeps a packet that is complete although the bus
   did not go idle; we throw it away.
 - Our bus runs at 100 kHz (measured: nine bytes in 976 to 1007 us), HTC's at 400 kHz. NOT changed here.
INFERRED: the word comes later than one byte (90 us): the panel got its ACK and starts one more byte, holds SDA low, and the STOP cannot be
 made. That is exactly the first fault above. The same word in the two-byte accelerometer read would explain the same fault there.
UNKNOWN: whether the thread really was late. gap= in the bus-clear line will say it: longest time between two looks at the bus in that transfer.
 Under 90 with got=9 speaks against it. To be read with leo_bus_tight=0; with 1 the wait for the last byte counts as one gap.
"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.dont_write_bytecode = True
sys.path.insert(0, W + r'\light\accel')
import apply as base  # noqa: E402  (its build and main, with the places below)

T, H = base.T, base.H
CPP = base.A + 'IOS7LeoHIDTouch.cpp'
SET = 'r=write_setup(s);if(r!=LEO_TOUCH_OK)'

EDITS = [
    (H, ' uint32_t bus_faults,bus_cleared,', ' uint32_t tight;               /* boot argument leo_bus_tight */\n'
     ' uint32_t got,extra_bytes;    /* bytes of this read; bytes that came after the last one */\n'
     ' uint64_t look_ns;uint32_t gap_us; /* longest time between two looks at the bus in this transfer */\n'
     ' uint32_t fault_first,fault_got,fault_gap,fault_line; /* the failure before the clear: last_diagnostic, got, gap_us, irq_high */\n'
     ' uint32_t bus_faults,bus_cleared,'),
    (T, ' if(now<s->transfer_start_ns)return LEO_TOUCH_CLOCK_ERROR;\n',
     ' if(now<s->transfer_start_ns)return LEO_TOUCH_CLOCK_ERROR;\n'
     ' if(s->look_ns<s->transfer_start_ns){s->look_ns=s->transfer_start_ns;s->gap_us=0;}\n'
     ' if(now>s->look_ns&&now-s->look_ns<4000000000ULL&&(uint32_t)(now-s->look_ns)/1000U>s->gap_us)s->gap_us=(uint32_t)(now-s->look_ns)/1000U;\n'
     ' s->look_ns=now;\n'),
    # ---- check of SCL and the write in one piece, the last byte, the end
    (T, 'static int address_to(LeoTouchState *s,uint32_t target,int reading)\n', r'''static uint32_t hold(LeoTouchState *s,uint32_t on,uint32_t before)
{return s->tight&&s->io.guard?s->io.guard(s->io.cookie,on,before):0U;}
static int send_word(LeoTouchState *s,uint32_t value)
{
 uint32_t g=hold(s,1U,0U);int r=write_setup(s);
 if(r==LEO_TOUCH_OK)wr(s,LEO_TOUCH_I2C,I2C_WRITE,value);
 (void)hold(s,0U,g);return r;
}
/* One byte; left = bytes still to come with this one. The LAST word must reach the controller while the last
 * byte is on the wire, one byte time (90 us) after the second-last came. HTC writes it in the interrupt. Here
 * the wait for the second-last byte runs with interrupts off, about 0.1 ms at a time, for
 * some ms: wait_status sleeps 2 ms after 256 looks, and then the word is late for certain. */
static int take_byte(LeoTouchState *s,uint32_t left,uint8_t *to)
{
 int r;uint32_t g,n,tries,status=0;
 for(tries=0;s->tight&&left==2U&&tries<40U;++tries){
  g=hold(s,1U,0U);
  for(n=0;n<200U;++n){status=rd(s,LEO_TOUCH_I2C,I2C_STATUS);if(status&(ERROR_MASK|READ_FULL))break;}
  if((status&(ERROR_MASK|READ_FULL))==READ_FULL){
   wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);*to=(uint8_t)rd(s,LEO_TOUCH_I2C,I2C_READ);
   (void)hold(s,0U,g);++s->got;return LEO_TOUCH_OK;
  }
  (void)hold(s,0U,g);
  if(status&ERROR_MASK){diagnostic(s,4U,status);return LEO_TOUCH_BUS_ERROR;}
 }
 r=wait_status(s,4U,READ_FULL,READ_FULL,1);if(r!=LEO_TOUCH_OK)return r;
 /* QSD8x50 NACK/STOP must precede consuming the second-last byte. */
 if(left==2U)wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);
 *to=(uint8_t)rd(s,LEO_TOUCH_I2C,I2C_READ);++s->got;return LEO_TOUCH_OK;
}
/* Linux msm_i2c_read_buffer, FLUSH: a STOP is sometimes ignored, asking twice in a row is a write error. */
static int read_end(LeoTouchState *s)
{
 uint32_t status,extra=0,count=0;int r;
 if(!s->tight)return wait_status(s,1U,BUS_ACTIVE,0U,0);
 for(;;){
  status=rd(s,LEO_TOUCH_I2C,I2C_STATUS);
  if((status&READ_FULL)&&extra<8U){
   if(extra&1U)wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);
   (void)rd(s,LEO_TOUCH_I2C,I2C_READ);++extra;++s->extra_bytes;continue;
  }
  if(!(status&BUS_ACTIVE))return LEO_TOUCH_OK;
  r=deadline(s,count++);if(r!=LEO_TOUCH_OK){diagnostic(s,1U,status);return r;}
  if(!(count&255U)){r=delay(s,2000U);if(r!=LEO_TOUCH_OK)return r;}
 }
}
static int address_to(LeoTouchState *s,uint32_t target,int reading)
'''),
    (T, ' ' + SET + 'return r;\n wr(s,LEO_TOUCH_I2C,I2C_WRITE,ADDRESS_BYTE|(target<<1)|(reading?1U:0U));\n',
     ' r=send_word(s,ADDRESS_BYTE|(target<<1)|(reading?1U:0U));if(r!=LEO_TOUCH_OK)return r;\n s->got=0;\n'),
    (T, '  ' + SET + 'break;\n  wr(s,LEO_TOUCH_I2C,I2C_WRITE,enable[i]|(i==2U?LAST_BYTE:0U));\n',
     '  r=send_word(s,enable[i]|(i==2U?LAST_BYTE:0U));\n'),
    (T, '  ' + SET + 'break;\n  uint32_t value=i?data[i-1U]:cmd;\n  wr(s,LEO_TOUCH_I2C,I2C_WRITE,value|(i==n?LAST_BYTE:0U));\n',
     '  uint32_t value=i?data[i-1U]:cmd;\n  r=send_word(s,value|(i==n?LAST_BYTE:0U));\n'),
    (T, '  if(r==LEO_TOUCH_OK)r=write_setup(s);\n  if(r==LEO_TOUCH_OK)wr(s,LEO_TOUCH_I2C,I2C_WRITE,cmd);\n',
     '  if(r==LEO_TOUCH_OK)r=send_word(s,cmd);\n'),
    # ---- the four reading loops
    (T, '''  r=wait_status(s,4U,READ_FULL,READ_FULL,1);
  if(r!=LEO_TOUCH_OK)return r;
  /* QSD8x50 NACK/STOP must precede consuming the second-last byte. */
  if(bytes-i==2U)wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);
  data[i]=(uint8_t)rd(s,LEO_TOUCH_I2C,I2C_READ);
 }
 return wait_status(s,1U,BUS_ACTIVE,0U,0);
''', '''  r=take_byte(s,bytes-i,&data[i]);
  if(r!=LEO_TOUCH_OK)return r;
 }
 return read_end(s);
'''),
    (T, '''  r=wait_status(s,4U,READ_FULL,READ_FULL,1);if(r!=LEO_TOUCH_OK)return auxiliary_complete(s,target,r);
  if(n-i==2U)wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);
  result[i]=(uint8_t)rd(s,LEO_TOUCH_I2C,I2C_READ);
 }
 r=wait_status(s,1U,BUS_ACTIVE,0U,0);if(r!=LEO_TOUCH_OK)return auxiliary_complete(s,target,r);
''', '''  r=take_byte(s,n-i,&result[i]);if(r!=LEO_TOUCH_OK)return auxiliary_complete(s,target,r);
 }
 r=read_end(s);if(r!=LEO_TOUCH_OK)return auxiliary_complete(s,target,r);
'''),
    (T, '''  r=wait_status(s,4U,READ_FULL,READ_FULL,1);if(r!=LEO_TOUCH_OK)break;
  if(n-i==2U)wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);
  result[i]=(uint8_t)rd(s,LEO_TOUCH_I2C,I2C_READ);
 }
 if(r==LEO_TOUCH_OK)r=wait_status(s,1U,BUS_ACTIVE,0U,0);
 r=auxiliary_complete(s,0x66U,r);
''', '''  r=take_byte(s,n-i,&result[i]);
 }
 if(r==LEO_TOUCH_OK)r=read_end(s);
 r=auxiliary_complete(s,0x66U,r);
'''),
    (T, '''  r=wait_status(s,4U,READ_FULL,READ_FULL,1);if(r!=LEO_TOUCH_OK)break;
  if(n-i==2U)wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);
  result[i]=(uint8_t)rd(s,LEO_TOUCH_I2C,I2C_READ);
 }
 if(r==LEO_TOUCH_OK)r=wait_status(s,1U,BUS_ACTIVE,0U,0);
 r=auxiliary_complete(s,0x10U,r);
''', '''  r=take_byte(s,n-i,&result[i]);
 }
 if(r==LEO_TOUCH_OK)r=read_end(s);
 r=auxiliary_complete(s,0x10U,r);
'''),
    # ---- after a fault
    (T, ' }else if(status&BUS_MASTER){\n', ' }else if(!s->tight&&(status&BUS_MASTER)){ /* tight: not onto the live bus, the clear does it with the pins off */\n'),
    (T, '  original_diag=s->last_diagnostic;original_status=s->last_status;\n  recovered=recover(s);\n',
     '''  original_diag=s->last_diagnostic;original_status=s->last_status;
  s->fault_first=original_diag;s->fault_got=s->got;s->fault_gap=s->gap_us;s->fault_line=s->irq_high;
  if(s->tight&&s->ready&&reading&&s->got==bytes&&r==LEO_TOUCH_TIMEOUT){ /* complete, only the bus is not free: clear it now, keep the packet */
   quarantine_bus(s);
   if(bus_ready(s))return LEO_TOUCH_OK;
   s->last_diagnostic=original_diag;s->last_status=original_status;return r;
  }
  recovered=recover(s);
'''),
    (T, ' uint32_t diag=s->last_diagnostic,status=s->last_status;\n',
     ' uint32_t diag=s->last_diagnostic,status=s->last_status;\n s->fault_first=diag;s->fault_got=s->got;s->fault_gap=s->gap_us;s->fault_line=s->irq_high;\n'),
    (T, ' ++s->bus_cleared;\n', ' if(s->tight&&(rd(s,LEO_TOUCH_I2C,I2C_STATUS)&READ_FULL))(void)rd(s,LEO_TOUCH_I2C,I2C_READ); /* a byte of before would shift the next packet */\n ++s->bus_cleared;\n'),
    # ---- driver
    (CPP, 'sent=%08x cmds=%08x resets=%u\\n",result,', 'sent=%08x cmds=%08x resets=%u first=%08x got=%u gap=%uus line=%u extra=%u tight=%u\\n",result,'),
    (CPP, '(unsigned)s->fault_commands,(unsigned)s->panel_resets);',
     '(unsigned)s->fault_commands,(unsigned)s->panel_resets,\n'
     '   (unsigned)s->fault_first,(unsigned)s->fault_got,(unsigned)s->fault_gap,(unsigned)s->fault_line,(unsigned)s->extra_bytes,(unsigned)s->tight);'),
    (CPP, '  initValid=1;initResult=result;publishSnapshot();\n',
     '  uint32_t tight=0;(void)PE_parse_boot_argn("leo_bus_tight",&tight,sizeof(tight));state.tight=tight==1U; /* 0 while the panel starts */\n'
     '  initValid=1;initResult=result;publishSnapshot();\n'),
]
base.EDITS, base.__doc__ = EDITS, __doc__

if __name__ == '__main__':
    base.main()
