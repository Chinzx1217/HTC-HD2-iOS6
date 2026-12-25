"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   I2C bus that repairs itself (for zImage-B14b). No argument = only look.

Fault: phone-gl-7.txt, 25 Dec about 00:07: one bus clear with result 0, then -3 for ever; touch, battery and backlight dead.

PROVEN (logs, or both sources read side by side)
 - the usual fault is bus=01012100: SCL high, SDA low, bus active, our controller not master: a chip on the bus holds SDA. In gl-1/3/4 it
   comes right after a microP accelerometer read; HTC's i2c-msm.c has a special case for exactly those reads (is_gsensor_msg).
 - all callers use one lock. No missing lock was found.
 - wait_status looked at the 20 ms limit before the status: a thread that did not run for 20 ms cut a good transfer in the middle.
 - our bus clear left out one step of HTC's msm_i2c_recover_bus_busy: emptying the controller after the pins were switched.
 - 1 s, then 3 s between clears; only touch, backlight and battery asked for a clear; with the screen dark touch did not ask.
 - nothing ever restarted the touch panel after the boot. HTC's driver does the same reset at probe and at every resume.
FOUND BY THE MODEL (bus_model_test.c)
 - the 9 clocks we already have free every chip that only stopped in the middle of a byte (all 256 bytes x 8 bits). So -3 for ever is
   not that: a chip hung and holds the line until it is reset, or our controller stays busy although both lines are high.
GUESSED
 - which chip hung at 00:07 (the first log lines do not say; `i2c` will), and that the panel restart frees it. If it was the microP,
   the bus stays dead with this patch too, only better logged.
NOT DONE: reset of the microP (GPIO91). HTC's Leo driver never pulses it; HTC's common microP driver has the pulse only as a debug entry.
"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
C, T, H, CPP, SER = A + 'leo_touch_bus_clear.h', A + 'leo_touch_transport.c', A + 'IOS7LeoTouchTransport.h', A + 'IOS7LeoHIDTouch.cpp', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'

EDITS = [
    # ---- the bus clear
    (C, ' * Caller holds the SAME touch/aux I2C lock. No data byte, panel reset,\n * charger command, arbitrary target or unbounded retry is issued here. */\n',
     ' * Caller holds the SAME touch/aux I2C lock. No panel reset, charger command or\n * unbounded retry here. The words that empty the controller are written while its\n'
     ' * pins are GPIOs, as in Linux, so no chip sees them. */\n'),
    (C, ' int (*mux)(void *,uint32_t pin,uint32_t function,uint32_t output,uint32_t drive);\n} LeoTouchBusClearIO;\n',
     ' int (*mux)(void *,uint32_t pin,uint32_t function,uint32_t output,uint32_t drive);\n LeoTouchClearNote *note; /* what was seen; may be 0 */\n uint32_t (*guard)(void *,uint32_t,uint32_t); /* as in LeoTouchIO */\n} LeoTouchBusClearIO;\n'),
    (C, '{uint32_t v=io->read(io->cookie,LEO_TOUCH_GPIO1,off);io->write(io->cookie,LEO_TOUCH_GPIO1,off,(v&~mask)|(bits&mask));}\n',
     '{uint32_t g=io->guard?io->guard(io->cookie,1,0):0,v=io->read(io->cookie,LEO_TOUCH_GPIO1,off);io->write(io->cookie,LEO_TOUCH_GPIO1,off,(v&~mask)|(bits&mask));if(io->guard)(void)io->guard(io->cookie,0,g);}\n'),
    (C, ' if(!(io->read(io->cookie,LEO_TOUCH_I2C,8)&0x101U))return LEO_TOUCH_OK;\n',
     ' LeoTouchClearNote unused,*note=io->note?io->note:&unused;const uint32_t status=io->read(io->cookie,LEO_TOUCH_I2C,8);\n'
     ' note->status_before=note->status_after=status;note->lines_before=note->lines_after=(io->read(io->cookie,LEO_TOUCH_I2C,0x10)>>8)&3U;note->clocks=0;\n'
     ' if(!(status&0x101U))return LEO_TOUCH_OK;\n'),
    (C, ' int result=LEO_TOUCH_OK,restore=0,clockHigh=0;uint32_t lines=0;\n', ' int result=LEO_TOUCH_OK,restore=0,clockHigh=0;uint32_t lines=0,slow=0;\n'),
    (C, ' if(!result){\n  for(unsigned n=0;n<9U;++n){\n',
     ''' if(!result){
  if(status&2U){io->write(io->cookie,LEO_TOUCH_I2C,0,0x200U);(void)io->read(io->cookie,LEO_TOUCH_I2C,0x0c);}
  else if(status&0x200U)io->write(io->cookie,LEO_TOUCH_I2C,0,0x2ffU);
  note->lines_before=io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c)&3U;
  for(unsigned n=0;n<9U&&slow<3U;++n){ /* SCL that stays low: 3 x 10 ms, not 9 */
'''),
    (C, '&1U)&&!io->delay_us(io->cookie,10000)){result=LEO_TOUCH_CLOCK_ERROR;break;}\n   clockHigh=(io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c)&1U)!=0;\n',
     '&1U)&&(++slow,!io->delay_us(io->cookie,10000))){result=LEO_TOUCH_CLOCK_ERROR;break;}\n   clockHigh=(io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c)&1U)!=0;++note->clocks;\n'),
    (C, '  lines=io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c);\n  if(!result&&', '  lines=io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c);note->lines_after=lines&3U;\n  if(!result&&'),
    (C, ' if(!result&&(io->read(io->cookie,LEO_TOUCH_I2C,8)&0x101U))result=LEO_TOUCH_TIMEOUT;\n',
     ' note->status_after=io->read(io->cookie,LEO_TOUCH_I2C,8);\n if(!result&&(note->status_after&0x101U))result=LEO_TOUCH_TIMEOUT;\n'),

    # ---- the state
    (H, ' * No IRQ, panel reset or button operation occurs during bus recovery. */\n',
     ' * No IRQ or button operation occurs during bus recovery. A bus that stays dead gets the\n * panel reset of the boot again (HTC does it at every resume), only from the touch poll. */\n'),
    (H, ' int (*recover_bus)(void *); /* optional, bounded GPIO95/96 bus clear */\n',
     ' int (*recover_bus)(void *); /* optional, bounded GPIO95/96 bus clear */\n'
     ' /* optional: on=1 stops interrupts and returns the state before, on=0 puts it back. Other drivers write\n  * the same GPIO registers; a read and its write must not have one of them in between. */\n'
     ' uint32_t (*guard)(void *,uint32_t on,uint32_t before);\n'),
    (H, 'typedef struct LeoTouchState {\n',
     '/* One bus clear. lines: bit 0 SCL, bit 1 SDA, 1 = high. */\n'
     'typedef struct LeoTouchClearNote {uint32_t status_before,status_after,lines_before,lines_after,clocks;} LeoTouchClearNote;\n'
     'typedef struct LeoTouchState {\n'),
    (H, ' uint64_t bus_recovery_after_ns;\n} LeoTouchState;\n', r''' uint64_t bus_recovery_after_ns;
 /* Serial command "i2c". trace, commands: the last four addresses (8 bit) and commands sent, newest lowest. */
 LeoTouchClearNote clear_note;
 uint32_t trace,commands,fault_trace,fault_commands,fault_diagnostic;
 uint32_t bus_faults,bus_cleared,bus_failed,sda_low,scl_low,lines_free;
 uint32_t panel_resets,panel_back,panel_pending,touch_faults,longest_dead_ms;
 uint64_t dead_since_ns,panel_after_ns,panel_next_ns;
} LeoTouchState;
'''),

    # ---- the transport
    (T, '''static int deadline(LeoTouchState *s,uint32_t count)
{
 uint64_t now=s->io.now_ns(s->io.cookie);
 if(now<s->transfer_start_ns)return LEO_TOUCH_CLOCK_ERROR;
 if(count>=s->io.poll_bound || now-s->transfer_start_ns>=TRANSFER_LIMIT_NS)
''', '''/* 20 ms, but never before 512 looks (two of the sleeps below): when this thread did not
 * run for 20 ms, the time says nothing about the bus, and giving up would leave a chip
 * in the middle of a byte. HTC allows 1 s. */
static int deadline(LeoTouchState *s,uint32_t count)
{
 uint64_t now=s->io.now_ns(s->io.cookie);
 if(now<s->transfer_start_ns)return LEO_TOUCH_CLOCK_ERROR;
 if(count>=s->io.poll_bound || (count>=512U && now-s->transfer_start_ns>=TRANSFER_LIMIT_NS))
'''),
    (T, '''  r=deadline(s,count++);
  if(r!=LEO_TOUCH_OK){diagnostic(s,phase,status);return r;}
  if(errors && (status&ERROR_MASK)){
   diagnostic(s,phase,status);return LEO_TOUCH_BUS_ERROR;
  }
  if((status&mask)==want)return LEO_TOUCH_OK;
''', '''  if(errors && (status&ERROR_MASK)){
   diagnostic(s,phase,status);return LEO_TOUCH_BUS_ERROR;
  }
  if((status&mask)==want)return LEO_TOUCH_OK;
  r=deadline(s,count++);
  if(r!=LEO_TOUCH_OK){diagnostic(s,phase,status);return r;}
'''),
    (T, ' wr(s,LEO_TOUCH_I2C,I2C_WRITE,ADDRESS_BYTE|(target<<1)|(reading?1U:0U));\n',
     ' wr(s,LEO_TOUCH_I2C,I2C_WRITE,ADDRESS_BYTE|(target<<1)|(reading?1U:0U));\n s->trace=(s->trace<<8)|(target<<1)|(reading?1U:0U);\n'),
    (T, '''/* A cleanup failure must stop traffic, not permanently disable the unrelated
 * microP and gauge. Only an admitted runtime owner may recover this quarantine.
 * Three GPIO clears one second apart, then every three seconds. No automatic init. */
static void quarantine_bus(LeoTouchState *s)
{
 if(s->ready){s->ready=0;s->bus_quarantined=1;}
}
''', '''/* A cleanup failure must stop traffic, not permanently disable the unrelated
 * microP and gauge. Only an admitted runtime owner may recover this quarantine.
 * The first clear comes at once, as in Linux; see bus_ready and panel_step. */
static void quarantine_bus(LeoTouchState *s)
{
 if(!s->ready)return;
 s->ready=0;s->bus_quarantined=1;++s->bus_faults;
 s->fault_trace=s->trace;s->fault_commands=s->commands;s->fault_diagnostic=s->last_diagnostic;
 if(!s->dead_since_ns)s->dead_since_ns=s->io.now_ns(s->io.cookie);
}
'''),
    (T, ''' /* Three quick clears, then one every 3 s for as long as it takes: a dead bus
  * means no touch and no backlight, which looks like a dead phone. */
 uint64_t wait=s->bus_recovery_attempts>=3U?3000000000ULL:1000000000ULL;
''', ''' /* Three clears 0.1 s apart, three 1 s apart, then one every 3 s for as long as it
  * takes: a dead bus means no touch and no backlight, which looks like a dead phone. */
 uint64_t wait=s->bus_recovery_attempts>=6U?3000000000ULL:s->bus_recovery_attempts>=3U?1000000000ULL:100000000ULL;
'''),
    (T, ''' if(result==LEO_TOUCH_GPIO_ERROR)s->bus_recovery_attempts=3U; /* mux uncertain */
 if(result!=LEO_TOUCH_OK || (rd(s,LEO_TOUCH_I2C,I2C_STATUS)&(BUS_ACTIVE|WRITE_FULL)))return 0;
''', ''' if(result==LEO_TOUCH_GPIO_ERROR&&s->bus_recovery_attempts<6U)s->bus_recovery_attempts=6U; /* mux uncertain */
 if(!(s->clear_note.lines_before&2U))++s->sda_low;
 if(!(s->clear_note.lines_before&1U))++s->scl_low;
 if(s->clear_note.lines_before==3U)++s->lines_free; /* only our controller was stuck */
 if(result!=LEO_TOUCH_OK || (rd(s,LEO_TOUCH_I2C,I2C_STATUS)&(BUS_ACTIVE|WRITE_FULL))){++s->bus_failed;return 0;}
 ++s->bus_cleared;
'''),
    (T, '''/* A transient idle readback alone must not replenish the budget. Permit a
 * new burst only after60s since the last clear AND subsequent real progress. */
static void bus_progress(LeoTouchState *s)
{
 if(s->bus_recovery_attempts){
  uint64_t now=s->io.now_ns(s->io.cookie);
  if(now>=s->bus_recovery_after_ns&&now-s->bus_recovery_after_ns>=59000000000ULL){
   s->bus_recovery_attempts=0;s->bus_recovery_after_ns=0;
  }
 }
}
''', '''/* A clear alone proves nothing, a complete transfer does: then the next fault starts
 * with quick clears again. 0.1 s between two clears always remains. */
static void bus_progress(LeoTouchState *s)
{
 s->bus_recovery_attempts=0;
 if(s->dead_since_ns){
  uint64_t now=s->io.now_ns(s->io.cookie),ns=now>s->dead_since_ns?now-s->dead_since_ns:0;
  uint32_t ms=ns>=4000000000000ULL?4000000U:(uint32_t)ns/1000000U;
  if(ns>=4000000000ULL&&ns<4000000000000ULL)ms=(uint32_t)(ns>>20); /* no 64-bit division; 5 % short */
  if(ms>s->longest_dead_ms)s->longest_dead_ms=ms;
  s->dead_since_ns=0;
 }
}
'''),
    (T, ' uint32_t region,out,oe,in,bit,value;int r=gpio_bank(pin,&region,&out,&oe,&in,&bit);\n', ' uint32_t region,out,oe,in,bit,value,before;int r=gpio_bank(pin,&region,&out,&oe,&in,&bit);\n'),
    (T, ' value=rd(s,region,out);wr(s,region,out,high?(value|bit):(value&~bit));\n if(direction)wr(s,region,oe,rd(s,region,oe)|bit);\n',
     ' before=s->io.guard?s->io.guard(s->io.cookie,1U,0U):0U;\n value=rd(s,region,out);wr(s,region,out,high?(value|bit):(value&~bit));\n if(direction)wr(s,region,oe,rd(s,region,oe)|bit);\n if(s->io.guard)(void)s->io.guard(s->io.cookie,0U,before);\n'),
    (T, 'static int note_error(LeoTouchState *s,int r)\n', '''static void controller_setup(LeoTouchState *s)
{
 uint32_t ns=rd(s,LEO_TOUCH_CLOCK,0x64U);
 wr(s,LEO_TOUCH_CLOCK,0x64U,(ns&0xfffff000U)|0x0a00U);
 wr(s,LEO_TOUCH_I2C,I2C_SELECT,0U);
 wr(s,LEO_TOUCH_I2C,I2C_CLOCK,0x35dU);
}
/* Touch poll only. The bus stays dead after three clears, or five touch reads in a row
 * ended in a bus fault: the reset and the set-up of the boot once more, 30 s apart at
 * least, 0.9 s long at most. Then a clear at once. The panel must take its enable
 * command before it is read again; until then the other chips use the bus as usual. */
static int panel_step(LeoTouchState *s)
{
 uint64_t now=s->io.now_ns(s->io.cookie);uint8_t id[4];int r;
 if(s->bus_quarantined!=0U || s->ready){
  if((s->panel_pending || (!s->ready&&s->bus_recovery_attempts>=3U) || s->touch_faults>=5U) && now>=s->panel_after_ns){
   s->panel_pending=1U;++s->panel_resets;
   (void)reset_panel(s);controller_setup(s);
   now=s->io.now_ns(s->io.cookie);s->panel_after_ns=now+30000000000ULL;s->panel_next_ns=0;s->bus_recovery_after_ns=0;
  }
 }
 if(!bus_ready(s))return LEO_TOUCH_NOT_READY;
 if(!s->panel_pending)return LEO_TOUCH_OK;
 if(now<s->panel_next_ns)return LEO_TOUCH_NOT_READY;
 s->panel_next_ns=now+500000000ULL;
 r=transfer(s,id,4U,1,3U); /* its first words, as at the boot */
 if(!s->ready)return LEO_TOUCH_NOT_READY;
 r=transfer(s,0,0,0,3U);
 if(r!=LEO_TOUCH_OK)return LEO_TOUCH_NOT_READY;
 s->panel_pending=0;s->touch_faults=0;s->high_polls=0;++s->panel_back;s->stage=LEO_TOUCH_STAGE_READY;bus_progress(s);
 return LEO_TOUCH_OK;
}
static int note_error(LeoTouchState *s,int r)
'''),
    (T, ' uint32_t i,cycle,ns;uint8_t id[4];int r=LEO_TOUCH_ARGUMENT;\n', ' uint32_t i,cycle;uint8_t id[4];int r=LEO_TOUCH_ARGUMENT;\n'),
    (T, '''  ns=rd(s,LEO_TOUCH_CLOCK,0x64U);
  wr(s,LEO_TOUCH_CLOCK,0x64U,(ns&0xfffff000U)|0x0a00U);
  wr(s,LEO_TOUCH_I2C,I2C_SELECT,0U);
  wr(s,LEO_TOUCH_I2C,I2C_CLOCK,0x35dU);
''', '  controller_setup(s);\n'),
    (T, ' if(!s || !report)return LEO_TOUCH_ARGUMENT;\n if(!bus_ready(s))return LEO_TOUCH_NOT_READY;\n',
     ' if(!s || !report)return LEO_TOUCH_ARGUMENT;\n if((!s->ready || s->panel_pending || s->touch_faults>=5U) && panel_step(s)!=LEO_TOUCH_OK)return LEO_TOUCH_NOT_READY;\n'),
    (T, ' r=transfer(s,packet,9U,1,1U);\n if(r!=LEO_TOUCH_OK)return note_error(s,r);\n',
     ' r=transfer(s,packet,9U,1,1U);\n if(r!=LEO_TOUCH_OK){if(!s->ready)++s->touch_faults;return note_error(s,r);}\n s->touch_faults=0;bus_progress(s);\n'),
    (T, 's->last_result=LEO_TOUCH_OK;bus_progress(s);\n *report=next;\n', 's->last_result=LEO_TOUCH_OK;\n *report=next;\n'),
    (T, ' s->transfer_start_ns=s->io.now_ns(s->io.cookie);\n int r=wait_status(s,1U,BUS_ACTIVE,0U,0);if(r==LEO_TOUCH_OK)r=address_to(s,target,0);\n',
     ' s->transfer_start_ns=s->io.now_ns(s->io.cookie);\n int r=wait_status(s,1U,BUS_ACTIVE,0U,0);if(r==LEO_TOUCH_OK){r=address_to(s,target,0);s->commands=(s->commands<<8)|cmd;}\n'),
    (T, '  if(cleanup!=LEO_TOUCH_OK)quarantine_bus(s);\n', '  if(cleanup!=LEO_TOUCH_OK){s->last_diagnostic=diag;quarantine_bus(s);}\n'),
    (T, ''' * attempt is first completed/cleaned on the same target; a quarantined bus
 * (cleanup failure, ready=0) is never retried inside the failed transfer.
 * A subsequent request may perform the separately bounded bus clear. */
''', ''' * attempt is first completed/cleaned on the same target; a quarantined bus
 * (cleanup failure, ready=0) gets its clear first, as in msm_i2c_xfer. bus_ready
 * spaces the clears, so a bus that fails again ends the request. */
'''),
    (T, ' if(!s->ready || attempt>=AUX_RETRIES)return 0;\n', ' if(attempt>=AUX_RETRIES || !bus_ready(s))return 0;\n'),

    # ---- the driver
    (CPP, ' static int recoverBus(void *);\n', ' static int recoverBus(void *);\n static uint32_t guard(void *,uint32_t,uint32_t);\n'),
    (CPP, '4096,recoverBus};', '4096,recoverBus,guard};'),
    (CPP, 'int IOHIDEventService::recoverBus(void *cookie)\n', '''uint32_t IOHIDEventService::guard(void *,uint32_t on,uint32_t before)
{
 return (uint32_t)ml_set_interrupts_enabled(on?FALSE:(boolean_t)before);
}
int IOHIDEventService::recoverBus(void *cookie)
'''),
    (CPP, ' const LeoTouchBusClearIO io={cookie,readRegister,writeRegister,delayMicroseconds,recoveryMux};\n int result=leo_touch_bus_clear(&io);\n'
          ' static unsigned notes;if(notes<8U){++notes;IOLog("IOS6LEO I2C GPIO95/96 bus-clear result=%d actual-idle-only\\n",result);}\n',
     r''' LeoTouchState *s=&((IOHIDEventService *)cookie)->state;const LeoTouchClearNote *n=&s->clear_note;
 const LeoTouchBusClearIO io={cookie,readRegister,writeRegister,delayMicroseconds,recoveryMux,&s->clear_note,guard};
 int result=leo_touch_bus_clear(&io);
 static unsigned notes;static uint64_t last;uint64_t now=nowNanoseconds(0);
 if(notes<40U || now-last>=60000000000ULL){
  if(notes<40U)++notes;
  last=now;
  IOLog("IOS6LEO I2C GPIO95/96 bus-clear result=%d scl/sda=%u/%u>%u/%u status=%x>%x clocks=%u faults=%u bus=%08x sent=%08x cmds=%08x resets=%u\n",result,
   (unsigned)(n->lines_before&1U),(unsigned)(n->lines_before>>1),(unsigned)(n->lines_after&1U),(unsigned)(n->lines_after>>1),(unsigned)n->status_before,(unsigned)n->status_after,
   (unsigned)n->clocks,(unsigned)s->bus_faults,(unsigned)s->fault_diagnostic,(unsigned)s->fault_trace,(unsigned)s->fault_commands,(unsigned)s->panel_resets);
 }
'''),
    (CPP, '   /* screen off: nobody can use a touch, leave the bus and the processor alone */\n',
     '   /* screen off: nobody can use a touch, leave the bus and the processor alone. A dead bus is repaired: the light needs it. */\n   if(!service->state.ready)service->poll();\n'),
    (CPP, ' const char *inject(const uint32_t *);\n', ' const char *inject(const uint32_t *);\n void busText(char *,size_t);\n'),
    (CPP, '/* Serial command "touch WORD". */\n', r'''/* Serial command "i2c": only numbers, no traffic, no lock. */
void IOHIDEventService::busText(char *text,size_t size)
{
 const LeoTouchState *s=&state;const LeoTouchClearNote *n=&s->clear_note;
 snprintf(text,size,"i2c %s faults=%u cleared=%u not-cleared=%u longest-dead=%u ms\n"
  " before a clear: sda-low=%u scl-low=%u lines-free=%u\n"
  " panel restarts=%u back=%u waiting=%u touch-faults-in-a-row=%u\n"
  " last clear: scl/sda=%u/%u>%u/%u status=%x>%x clocks=%u\n last fault: bus=%08x sent=%08x cmds=%08x\n",
  s->ready?"ok":"DEAD",(unsigned)s->bus_faults,(unsigned)s->bus_cleared,(unsigned)s->bus_failed,(unsigned)s->longest_dead_ms,
  (unsigned)s->sda_low,(unsigned)s->scl_low,(unsigned)s->lines_free,(unsigned)s->panel_resets,(unsigned)s->panel_back,(unsigned)s->panel_pending,(unsigned)s->touch_faults,
  (unsigned)(n->lines_before&1U),(unsigned)(n->lines_before>>1),(unsigned)(n->lines_after&1U),(unsigned)(n->lines_after>>1),(unsigned)n->status_before,(unsigned)n->status_after,(unsigned)n->clocks,
  (unsigned)s->fault_diagnostic,(unsigned)s->fault_trace,(unsigned)s->fault_commands);
}
extern "C" void ios6leo_i2c_text(char *text,size_t size)
{
 if(leoAuxBusOwner)leoAuxBusOwner->busText(text,size);
 else snprintf(text,size,"i2c: no touch service\n");
}
/* Serial command "touch WORD". */
'''),

    # ---- the console
    (SER, ' }else if(word(line,"touch",&rest)){\n', ''' }else if(word(line,"i2c",&rest)){
  static char text[640];ios6leo_i2c_text(text,sizeof(text));
  for(const char *p=text;*p;){char part[120];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}
 }else if(word(line,"touch",&rest)){
'''),
    (SER, '  usb_printf(" accel [read]    accelerometer x/y/z; read = sample for 30 s\\n");\n',
     '  usb_printf(" i2c             bus of touch, light and battery: faults, clears, panel restarts\\n");\n  usb_printf(" accel [read]    accelerometer x/y/z; read = sample for 30 s\\n");\n'),
    (SER, 'static void bt_emit(const char *line)\n', 'extern "C" void ios6leo_i2c_text(char *,size_t); /* IOS7LeoHIDTouch.cpp */\nstatic void bt_emit(const char *line)\n'),
]


def build(undo=False):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and b not in a and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:90]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    texts = build(undo)
    print('all places found;', len(texts), 'files would change')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in texts.items():
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
