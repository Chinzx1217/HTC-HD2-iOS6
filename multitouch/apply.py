"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   two fingers (leo_touch_multi) and the touch line watch
(leo_touch_watch) into the kernel tree. Without a word: check only.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo takes exactly the added text out again.
Places are found by their text, so other changes to the same files do not matter."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
HID, SER = A + 'IOS7LeoHIDTouch.cpp', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
SRC = W + r'\multitouch\src' + '\\'
NEW = ['leo_touch_multi.h', 'IOS6LeoTouchTimes.h']

FUNCTIONS = r'''/* ---- two fingers (leo_touch_multi), watching the line (leo_touch_watch), delays ---- */
bool IOHIDEventService::sendFrame(void)
{
#if LEO_TOUCH_DELIVER
 if(!queue->enqueue(&leoTouchFrame,leoTouchFrameBytes))return false;
#endif
 /* The counters, logs and "last packet" keep their one-finger form. */
 unsigned shown=leoTouchFrameBytes>sizeof(LeoHIDPacket) && !(leoTouchFrame.finger[0].options&0x20000U)?1U:0U;
 pendingPacket.header=leoTouchFrame.header;pendingPacket.header.eventCount=2;
 pendingPacket.hand=leoTouchFrame.hand;pendingPacket.finger=leoTouchFrame.finger[shown];
 commitPacket();return true;
}
void IOHIDEventService::pollFrame(const LeoTouchReport &report,uint32_t tapLimit)
{
 LeoMultiFrame frame;
 if(!leo_multi_update(&leoTouchTracker,report.raw,nowNanoseconds(this),tapLimit,leoTouchFast>0,(uint32_t)leoTouchMulti,&frame))return;
 leoTouchFrameBytes=leo_multi_packet(&frame,mach_absolute_time(),getRegistryEntryID(),&leoTouchFrame);
 if(!leoTouchFrameBytes)return;
 if(sendFrame())return;
 pending=true;leo_touch_inc(&queueFailures);publishSnapshot();
 if(queueErrors<4U){++queueErrors;IOLog("IOS7LEO TOUCH queue-full; retained pending frame, no new hardware read\n");}
}
/* Looks at the panel's line every few ms (one register, not the shared bus) and lets
 * the normal poll run when a report waits, or at the normal pace. True = only looked.
 * Two points for iOS stay at least 9 ms apart, see tick(). */
bool IOHIDEventService::watch(IOTimerEventSource *source)
{
 if(leoTouchWatch<0){uint32_t v=0;(void)PE_parse_boot_argn("leo_touch_watch",&v,sizeof(v));leoTouchWatch=v>10U?10:(int)v;}
 if(!leoTouchWatch)return false;
 uint64_t now=nowNanoseconds(this);
 bool high=(readRegister(this,LEO_TOUCH_GPIO1,0x858U)&(1U<<24))!=0;
 if(leoTouchTimes.on){leo_times_taken(&leoTouchTimes,now,(uint32_t)queue->readerHead());leo_times_line(&leoTouchTimes,now,high);}
 if(pending || now>=leoTouchFullAt || (!high && now>=leoTouchReadAt+9000000ULL)){
  leoTouchReadAt=now;leoTouchFullAt=now+(previousDown && leoTouchFast>0?10000000ULL:20000000ULL);return false;
 }
 return source->setTimeoutMS(leo_touch_watch_ms(previousDown))==kIOReturnSuccess;
}
/* Serial command "touch WORD". */
extern "C" void ios6leo_touch_command(const char *what,void (*emit)(const char *))
{
 static const char *const names[LEO_TIME_KINDS]={"line","read","queue","total","taken","gap"};
 LeoTouchTimes *t=&leoTouchTimes;char text[160];
 if(what[0]=='r'){
  t->recording=0;t->records=0;OSMemoryBarrier();t->recording=1;
  emit("touch: recording the next 512 reports, then: touch dump\n");
 }else if(what[0]=='d' && what[1]=='u'){
  t->recording=0;
  for(uint32_t i=0;i<t->records;i++){
   const uint8_t *r=t->record[i].raw;
   snprintf(text,sizeof(text),"T %u %02x%02x%02x%02x%02x%02x%02x%02x%02x\n",(unsigned)(t->record[i].ms-t->record[0].ms),r[0],r[1],r[2],r[3],r[4],r[5],r[6],r[7],r[8]);
   emit(text);
  }
  snprintf(text,sizeof(text),"touch: %u reports\n",(unsigned)t->records);emit(text);
 }else if(what[0]=='d'){
  while(*what && *what!=' ')what++;
  while(*what==' ')what++;
  if(*what=='o'){t->on=0;emit("touch: delays off\n");return;}
  if(!t->on || *what=='n'){
   t->on=0;OSMemoryBarrier();
   for(int i=0;i<LEO_TIME_KINDS;i++){t->count[i]=t->least[i]=t->most[i]=0;t->sum[i]=0;}
   t->highNs=t->readNs=t->readEndNs=t->sentNs=0;t->waiting=t->down=0;OSMemoryBarrier();t->on=1;
   emit("touch: measuring; use the screen, then: touch delay (new = start again, off = stop)\n");return;
  }
  for(int i=0;i<LEO_TIME_KINDS;i++){
   snprintf(text,sizeof(text),"touch %s: n=%u least=%u average=%u most=%u us\n",names[i],(unsigned)t->count[i],(unsigned)t->least[i],
    t->count[i]?(unsigned)(t->sum[i]/t->count[i]):0U,(unsigned)t->most[i]);
   emit(text);
  }
 }else if(what[0]=='m'){
  LeoMultiTouch *m=&leoTouchTracker;
  snprintf(text,sizeof(text),"touch multi=%d watch=%d two-finger-reports=%u shared-axis=%u rows-exchanged=%u finger1=%u finger2=%u\n",
   leoTouchMulti,leoTouchWatch,(unsigned)m->pairs,(unsigned)m->sharedReports,(unsigned)m->exchanged,(unsigned)m->slot[0].down,(unsigned)m->slot[1].down);
  emit(text);
 }else emit("usage: touch | touch multi | touch delay [new|off] | touch record | touch dump\n");
}
'''

# (file, text that is there, 'before' | 'after', text put there)
EDITS = [
    (HID, '#include "leo_touch_tap.h"\n', 'after', '#include "leo_touch_multi.h"\n#include "IOS6LeoTouchTimes.h"\n'),
    (HID, 'static LeoTouchTap leoTouchTap;\n', 'after', '''/* Boot arguments, -1 = not read yet; both default 0 = everything as before. */
static int leoTouchMulti=-1,leoTouchWatch=-1;
static uint64_t leoTouchReadAt,leoTouchFullAt;
static LeoMultiTouch leoTouchTracker;
static LeoHIDFrame leoTouchFrame;
static uint32_t leoTouchFrameBytes;
static LeoTouchTimes leoTouchTimes;
static uint32_t leo_touch_watch_ms(bool down)
{return down || leoTouchWatch>5?(uint32_t)leoTouchWatch:5U;}
'''),
    (HID, ' void poll(void);\n', 'after', ' bool sendFrame(void);void pollFrame(const LeoTouchReport &,uint32_t);bool watch(IOTimerEventSource *);\n'),
    (HID, '  uint64_t begin=mach_absolute_time();\n  service->poll();\n', 'before', '  if(leoTouchWatch && service->watch(source))return;\n'),
    (HID, '  if(leoTouchFast && down){\n', 'before',
     '  if(leoTouchWatch>0){result=source->setTimeoutMS(leo_touch_watch_ms(down));armed=true;leoTouchFastDeadline=0;}else\n'),
    (HID, 'void IOHIDEventService::commitPacket(void)\n', 'before', FUNCTIONS),
    (HID, ' bool down=(pendingPacket.finger.options&0x20000U)!=0;\n', 'after',
     ' if(leoTouchTimes.on)leo_times_sent(&leoTouchTimes,nowNanoseconds(this),(uint32_t)queue->writerTail(),down);\n'),
    (HID, ' UInt32 head=queue->readerHead();\n', 'after',
     ' if(leoTouchTimes.on)leo_times_taken(&leoTouchTimes,nowNanoseconds(this),(uint32_t)head);\n'),
    (HID, ' if(pending && opened){\n', 'before',
     ' if(leoTouchMulti>0 && pending && opened && !sendFrame()){leo_touch_inc(&queueFailures);publishSnapshot();IOLockUnlock(lock);return;}\n'),
    (HID, ' LeoTouchReport report;int result=leo_touch_transport_poll(&state,&report);\n', 'before',
     ' uint64_t readAt=leoTouchTimes.on?nowNanoseconds(this):0;\n'),
    (HID, ' LeoTouchReport report;int result=leo_touch_transport_poll(&state,&report);\n', 'after',
     ''' if(readAt)leo_times_read(&leoTouchTimes,readAt,nowNanoseconds(this),state.irq_high,result);
 if(result>0 && leoTouchTimes.recording)leo_times_record(&leoTouchTimes,nowNanoseconds(this),report.raw);
'''),
    (HID, ' if(tapLimit)leo_tap_filter(&leoTouchTap,', 'before',
     ''' if(leoTouchMulti<0){uint32_t v=0;(void)PE_parse_boot_argn("leo_touch_multi",&v,sizeof(v));leoTouchMulti=v&1U?(int)(v&7U):0;}
 if(leoTouchMulti>0){pollFrame(report,(uint32_t)tapLimit);IOLockUnlock(lock);return;}
'''),
    (HID, ' queue->discardAll();observedHead=0;\n', 'after', ' if(!buttons)leo_multi_reset(&leoTouchTracker);\n'),
    (SER, 'void ios6leo_touch_stats(uint32_t out[8]);\n', 'after', 'void ios6leo_touch_command(const char *what,void (*emit)(const char *));\n'),
    (SER, '  uint32_t t[8];ios6leo_touch_stats(t);\n', 'before', '''  while(*rest==' ')rest++;
  if(*rest){ios6leo_touch_command(rest,bt_emit);usb_printf("hd2> ");return;}
'''),
]


def build(undo):
    texts, bad = {}, 0
    for path, at, where, add in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        here = t.find(at.split('\n')[0].encode())
        end = b'\r\n' if here >= 0 and t[t.find(b'\n', here) - 1:t.find(b'\n', here)] == b'\r' else b'\n'
        a, b = (x.encode().replace(b'\n', end) for x in (at, add))
        both = a + b if where == 'after' else b + a
        old, new = (both, a) if undo else (a, both)
        if t.count(old) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr(at[:60]), t.count(old))
            bad = 1
            continue
        texts[path] = t.replace(old, new)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


if __name__ == '__main__':
    args = sys.argv[1:]
    undo = args[:1] == ['undo']
    there = [os.path.exists(A + n) for n in NEW]
    if undo and not all(there) or not undo and any(there):
        sys.exit('NOTHING WRITTEN: the new headers are ' + ('not ' if undo else 'already ') + 'in the tree')
    texts = build(undo)
    print('all places found;', len(texts) + len(NEW), 'files would change')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in list(texts.items()) + [(n, open(SRC + n, 'rb').read()) for n in NEW]:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        for n in NEW:
            if undo:
                os.remove(A + n)
            else:
                with open(A + n, 'wb') as f:
                    f.write(open(SRC + n, 'rb').read())
        print('UNDONE' if undo else 'WRITTEN')
