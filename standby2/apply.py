"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   for kernel B6, on top of standby, hd2-settings and usb-media.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Places are found by their text;
"NO SINGLE MATCH" names a place another patch changed, nothing is written then. Undo puts exactly the old text back.

With no boot argument and no serial command everything behaves as before. What switches what on:
 leo_offfast=1, or `standby fast on|off` while running (`standby fast` tells the state):
   keys  a key reaches iOS in the look that settles it, not one look later; 6 ms instead of 20 between looks while a key settles
   off   a failed "light out" is tried again every half second instead of being given up after two tries
 `standby times` / `standby times off`: one line for each screen on/off
 leo_sb 32 (already there): full clock at the first look that sees a key, and before the light goes on (was: up to 40 ms after)
 leo_sb 1 (already there): the USB mux thread too waits 250 ms instead of 20 while the cable is out"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
HID, LIGHT = A + 'IOS7LeoHIDTouch.cpp', A + 'IOS7LeoBacklight.cpp'
SB, MUX = A + 'IOS6LeoStandby.h', A + 'IOS6LeoUsbMux.h'

DRAIN = '''  if(!queue->enqueue(&packet,sizeof(packet)))break;
  buttonLast=packet;buttonLastValid=true;leoLastPhysicalButtonUsage=packet.usage;if(packet.usage==0x30U){if(packet.down)++leoPowerQueueDown;else ++leoPowerQueueUp;}leo_button_pop(&buttonFIFO);
  if(eventLogs<64U){++eventLogs;IOLog("IOS6LEO BUTTONS delivered page=%u usage=%x down=%u time=%llu sender=%llu\\n",
   (unsigned)packet.page,(unsigned)packet.usage,(unsigned)packet.down,packet.timeStamp,packet.sender);}
 }
'''
DRAIN_HEAD = ' LeoButtonPacket packet;\n if(opened)while(leo_button_peek(&buttonFIFO,&packet)){\n'
COMMENT = ' /* Drain captured transitions in order; never coalesce keyboard down/up. */\n'

# (group, file, old text, new text), each old text exactly once
EDITS = [
    # ---- keys ----
    ('keys', HID, ' void pollButtons(void);\n', ' void pollButtons(void);void sendButtons(void);\n'),
    ('keys', HID, COMMENT + DRAIN_HEAD + DRAIN, ' sendButtons();\n'),
    ('keys', HID, 'void IOHIDEventService::pollButtons(void)\n{\n',
     COMMENT[1:] + 'void IOHIDEventService::sendButtons(void)\n{\n' + DRAIN_HEAD + DRAIN + '}\nvoid IOHIDEventService::pollButtons(void)\n{\n'),
    ('keys', HID, 'void IOHIDEventService::tick(OSObject *owner,IOTimerEventSource *source)\n{\n',
     '''/* A key changed but is not settled yet. Power has two inputs, bits 1 and 4, and one result, bit 1. */
static bool leo_buttons_moving(const LeoButtonsState *s)
{
 uint32_t c=s->candidate,t=s->stable;
 return ((c^t)&~18U)!=0||((c&18U)!=0)!=((t&2U)!=0);
}
void IOHIDEventService::tick(OSObject *owner,IOTimerEventSource *source)
{
'''),
    ('keys', HID, '|| service->buttonState.candidate)again=20; /* a key is moving */\n',
     '|| service->buttonState.candidate)again=20; /* a key is moving */\n  if(leo_buttons_moving(&service->buttonState)&&ios6leo_off_fast)again=6; /* settled after 5 ms */\n'),
    ('keys', HID, ' if(powerEdge)ios6leo_physical_power_key(powerEdge==1U,powerTime);\n',
     ''' if(buttonState.candidate)ios6leo_sb_awake(); /* full clock before iOS hears of the key */
 if(powerEdge){
  uint64_t seen=buttonState.since[1]>buttonState.since[4]?buttonState.since[1]:buttonState.since[4];
  ios6leo_ot_key(powerEdge==1U,seen,powerTime);
  ios6leo_physical_power_key(powerEdge==1U,powerTime);
 }
 /* Only after the light: iOS may light the screen because of this very packet. */
 if(ios6leo_off_fast&&buttonFIFO.count){IOLockLock(lock);sendButtons();IOLockUnlock(lock);}
'''),
    ('keys', HID, 'extern "C" int ios6leo_display_is_dark(void);\n', '''extern "C" int ios6leo_display_is_dark(void);
extern "C" void ios6leo_sb_awake(void); /* IOS6LeoStandby.h, also the five below */
extern "C" volatile uint32_t ios6leo_off_fast; /* leo_offfast=1 */
extern "C" void ios6leo_ot_key(unsigned down,uint64_t seen,uint64_t now);
extern "C" void ios6leo_ot_touch(void);
extern "C" void ios6leo_ot_light(uint32_t level,uint64_t asked,uint64_t begun,int result);
'''),
    # ---- the switch for keys and off ----
    ('fast', SB, 'static void leo_sb_start(void)\n{\n', '''extern "C" {volatile uint32_t ios6leo_off_fast;} /* leo_offfast=1: IOS7LeoHIDTouch.cpp, IOS7LeoBacklight.cpp */
static void leo_sb_start(void)
{
 uint32_t fast=0;if(PE_parse_boot_argn("leo_offfast",&fast,sizeof(fast))&&fast==1U)ios6leo_off_fast=1;
'''),
    ('fast', SB, ' }else if(!strncmp(rest,"clear",5)){\n', ''' }else if(!strncmp(rest,"fast",4)){
  rest+=4;while(*rest==' ')++rest;
  if(!strncmp(rest,"on",2))ios6leo_off_fast=1;else if(!strncmp(rest,"off",3))ios6leo_off_fast=0;
  emit(ios6leo_off_fast?"standby fast: on\\n":"standby fast: off\\n");return;
 }else if(!strncmp(rest,"clear",5)){
'''),
    # ---- awake ----
    ('awake', SB, 'int ios6leo_cpu_dark(int slow);\n', 'int ios6leo_cpu_dark(int slow);\nboolean_t ml_set_interrupts_enabled(boolean_t);\n'),
    ('awake', SB, 'static uint64_t leoSbDarkSince,leoSbNextCheck;\n', 'static uint64_t leoSbDarkSince,leoSbNextCheck,leoSbAwakeUntil;\n'),
    ('awake', SB, ' int r=ios6leo_cpu_dark(slow?1:0);\n',
     ' boolean_t enabled=ml_set_interrupts_enabled(FALSE); /* the key timer and ios6leo_sb_awake both come here */\n int r=ios6leo_cpu_dark(slow?1:0);\n'),
    ('awake', SB, ' }else if(r>=0){leoSbSlow=false;++leoSbClockUp;}\n',
     ' }else if(r>=0){leoSbSlow=false;++leoSbClockUp;}\n else leoSbClockBad=true;       /* the key timer tries again once a second */\n ml_set_interrupts_enabled(enabled);\n'),
    ('awake', SB, '/* From the key timer, every 20 or 40 ms, thread context, no lock held. */\n',
     '''/* A key moves, or the light is about to go on: full clock now, and none lower for 10 s. Any thread. */
extern "C" void ios6leo_sb_awake(void)
{
 if(!leoSbMask&&!leoSbSlow)return;
 leoSbAwakeUntil=mach_absolute_time()+10ULL*LEO_SB_S;
 if(leoSbSlow&&!leoSbClockBad)leo_sb_clock(false);
}
/* From the key timer, every 20 or 40 ms, thread context, no lock held. */
'''),
    ('awake', SB, '&&now-leoSbDarkSince>=10ULL*LEO_SB_S;\n', '&&now-leoSbDarkSince>=10ULL*LEO_SB_S&&now>=leoSbAwakeUntil;\n'),
    ('awake', LIGHT, 'extern "C" int ios6leo_hardware_backlight(uint32_t level);\n', '''extern "C" int ios6leo_hardware_backlight(uint32_t level);
extern "C" void ios6leo_sb_awake(void); /* IOS6LeoStandby.h, also the three below */
extern "C" volatile uint32_t ios6leo_off_fast; /* leo_offfast=1 */
extern "C" void ios6leo_ot_ask(unsigned power);
extern "C" void ios6leo_ot_done(uint32_t state);
'''),
    ('awake', LIGHT, '        uint32_t requestedValue=(uint32_t)level->unsigned64BitValue();\n',
     '        uint32_t requestedValue=(uint32_t)level->unsigned64BitValue();\n        ios6leo_ot_ask(0);if(requestedValue)ios6leo_sb_awake();\n'),
    ('awake', LIGHT, '    IOLockLock(hardwareLock);\n    powerObservation.last_power_state=state;\n',
     '    ios6leo_ot_ask(1);if(state)ios6leo_sb_awake(); /* full clock before the first picture */\n    IOLockLock(hardwareLock);\n    powerObservation.last_power_state=state;\n'),
    # ---- times ----
    ('times', SB, 'static uint32_t leo_sb_steps(void)\n', '''/* `standby times`: where the time goes between a key or finger and the screen. Diagnostic, no lock.
 * base = the first look that saw the key change, or the finger leaving the glass. */
#include "IOS7LeoIOStats.h"
static volatile uint32_t leoOtOn;static uint32_t leoOtPrinted=2;
static struct {uint64_t base,settled,ask,power,wrote,last,gap,cardNs,cardReads;uint32_t source,waitUs,busUs;int result;bool open,lit;} leoOt;
static void leo_ot_look(void)
{
 uint64_t now=mach_absolute_time();
 if(leoOt.last&&now-leoOt.last>leoOt.gap)leoOt.gap=now-leoOt.last;
 leoOt.last=now;
}
static void leo_ot_begin(uint32_t source,uint64_t seen,uint64_t now)
{
 struct ios7leo_io_stats io;uint64_t last=leoOt.last;
 bzero(&io,sizeof(io));ios7leo_sd_io_snapshot(&io);bzero(&leoOt,sizeof(leoOt));
 leoOt.last=last;leoOt.source=source;leoOt.base=seen;leoOt.settled=now;leoOt.cardNs=io.sd_busy_ns;leoOt.cardReads=io.sd_requests;leoOt.open=true;
}
extern "C" void ios6leo_ot_key(unsigned down,uint64_t seen,uint64_t now)
{if(leoOtOn&&(down!=0)==(ios6leo_display_is_dark()!=0))leo_ot_begin(1,seen,now);} /* pressed in the dark, or let go while lit */
extern "C" void ios6leo_ot_touch(void)
{
 if(!leoOtOn)return;
 uint64_t now=mach_absolute_time();
 if(!leoOt.open||leoOt.source!=1U||now-leoOt.base>=3ULL*LEO_SB_S)leo_ot_begin(2,now,now);
}
extern "C" void ios6leo_ot_light(uint32_t level,uint64_t asked,uint64_t begun,int result)
{
 bool lit=level!=0;
 if(!leoOtOn||(leoOt.wrote&&!leoOt.result&&leoOt.lit==lit))return; /* the first good one counts */
 leoOt.wrote=mach_absolute_time();leoOt.lit=lit;leoOt.result=result;
 leoOt.waitUs=(uint32_t)((begun-asked)/1000ULL);leoOt.busUs=(uint32_t)((leoOt.wrote-begun)/1000ULL);
}
extern "C" void ios6leo_ot_ask(unsigned power)
{if(leoOtOn){if(power)leoOt.power=mach_absolute_time();else leoOt.ask=mach_absolute_time();}}
static int leo_ot_ms(uint64_t at){return at&&at>=leoOt.base?(int)((at-leoOt.base)/1000000ULL):-1;}
extern "C" void ios6leo_ot_done(uint32_t state)
{
 if(!leoOtOn||leoOtPrinted==state)return; /* iOS asks for "on" twice */
 static const char *const names[3]={"iOS itself","key","finger"};
 uint64_t now=mach_absolute_time();struct ios7leo_io_stats io;
 if(!leoOt.open||now-leoOt.base>3ULL*LEO_SB_S)leo_ot_begin(0,now,now);
 bzero(&io,sizeof(io));ios7leo_sd_io_snapshot(&io);
 bool known=leoOt.wrote&&leoOt.lit==(state!=0);
 IOLog("IOS6LEO SCREENTIME %s by %s: settled +%d, light +%d (waited %u us, bus %u us, result %d), iOS brightness +%d, iOS power +%d, end +%d ms; key look gap %u ms, card %u reads %u ms\\n",
  state?"on":"off",names[leoOt.source],leo_ot_ms(leoOt.settled),known?leo_ot_ms(leoOt.wrote):-1,known?(unsigned)leoOt.waitUs:0U,known?(unsigned)leoOt.busUs:0U,
  known?leoOt.result:0,leo_ot_ms(leoOt.ask),leo_ot_ms(leoOt.power),leo_ot_ms(now),(unsigned)(leoOt.gap/1000000ULL),
  (unsigned)(io.sd_requests-leoOt.cardReads),(unsigned)((io.sd_busy_ns-leoOt.cardNs)/1000000ULL));
 leoOt.open=false;leoOtPrinted=state;
}
static uint32_t leo_sb_steps(void)
'''),
    ('times', SB, ' if(!leoSbMask&&!leoSbDark&&!leoSbSlow)return;\n', ' if(leoOtOn)leo_ot_look();\n if(!leoSbMask&&!leoSbDark&&!leoSbSlow)return;\n'),
    ('times', SB, ' if(!strncmp(rest,"set",3)){\n', ''' if(!strncmp(rest,"times",5)){
  rest+=5;while(*rest==' ')++rest;
  bool on=strncmp(rest,"off",3)!=0;leoOtOn=0;bzero(&leoOt,sizeof(leoOt));leoOtPrinted=2;leoOtOn=on?1U:0U;
  emit(on?"standby times: one line for each screen on or off\\n":"standby times: off\\n");return;
 }
 if(!strncmp(rest,"set",3)){
'''),
    ('times', HID, ' leo_touch_inc(&enqueued);if(down)', ' if(!down&&previousDown)ios6leo_ot_touch();\n leo_touch_inc(&enqueued);if(down)'),
    ('times', HID, ' IOLockLock(lock);int r=leo_microp_set_backlight(level,micropWrite,this);publishSnapshot();IOLockUnlock(lock);return r;\n',
     ''' uint64_t asked=mach_absolute_time();IOLockLock(lock);uint64_t begun=mach_absolute_time();
 int r=leo_microp_set_backlight(level,micropWrite,this);publishSnapshot();IOLockUnlock(lock);
 ios6leo_ot_light(level,asked,begun,r);return r;
'''),
    ('times', LIGHT, '    IOLog("IOS6LEO DISPLAY applied native-power=', '    ios6leo_ot_done(state);\n    IOLog("IOS6LEO DISPLAY applied native-power='),
    # ---- off ----
    ('off', LIGHT, '    unsigned levelRetries,levelRetryTicks;\n', '    unsigned levelRetries,levelRetryTicks,offWait;\n'),
    ('off', LIGHT, '    levelRetries=levelRetryTicks=blankTicks=0;\n', '    levelRetries=levelRetryTicks=blankTicks=offWait=0;\n'),
    ('off', LIGHT, '    if(physicalRetries){\n        if(physicalBlank ', '    if(offWait)--offWait;\n    else if(physicalRetries){\n        if(physicalBlank '),
    ('off', LIGHT, '            if(result){++powerObservation.hardware_errors;appliedKnown=false;}\n            else{appliedLevel=0;',
     '''            if(result){++powerObservation.hardware_errors;appliedKnown=false;
                /* The bus may need a second to recover. A screen that should be dark is never given up. */
                if(!physicalRetries&&ios6leo_off_fast){physicalRetries=1;offWait=25;}}
            else{appliedLevel=0;'''),
    # ---- mux ----
    ('mux', MUX, 'now-last<5000U?5:20);', 'now-last<5000U?5:ios6leo_sb_wait(0,20));'),
    ('mux', MUX, 'static void mux_thread(void *,wait_result_t)\n{\n',
     'extern "C" uint32_t ios6leo_sb_wait(unsigned who,uint32_t ms); /* IOS6LeoStandby.h */\nstatic void mux_thread(void *,wait_result_t)\n{\n'),
]


def build(undo=False):
    texts, bad = {}, 0
    for group, path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1:
            print('NO SINGLE MATCH', group, os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    undo = args[:1] == ['undo']
    if not undo and b'ios6leo_sb_awake' in open(SB, 'rb').read():
        sys.exit('NOTHING WRITTEN: already in the tree')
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
