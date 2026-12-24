"""apply.py [check | write | undo | out DIR] [ROOT]   accelerometer and compass must never stay off for a whole boot.
 leo_touch_transport.c  a transfer whose thread was held up for 20 ms is no error; a read that is given up lets the bus go
 IOS6LeoAccel.h, IOS6LeoCompass.h  "busy" answers are asked again after 5 ms; after a fault: pause, new start, for ever
ROOT = the work folder (default), or a copy of it such as b2\\m; the two headers are not in b2\\m as long as no other patch
changes them, then copy them there first. Refuses while ROOT\\out\\BUILD.lock exists."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
BUS, ACC, MAG = 'leo_touch_transport.c', 'IOS6LeoAccel.h', 'IOS6LeoCompass.h'

PAUSE = ''' if(!usable || consecutive>=LEO_ACCEL_CONSECUTIVE || score>=LEO_ACCEL_SCORE){
  /* Never off for good: the touch driver clears a stuck bus by itself; pause,
   * then wake the chip from the start. The pause grows while nothing works. */
  uint32_t rest=leo_accel_pause_ms(pauses);++pauses;++paused;
  awake=false;consecutive=score=0;notBefore=now+(uint64_t)rest*LEO_ACCEL_MS;%s
  if(paused<=16U)IOLog("IOS6LEO %s paused %%u ms (%%s), then a new start\\n",(unsigned)rest,usable?"repeated errors":"bus fault");
  return rest;
 }
'''
RETRY = ''' /* Busy: the same transfer again in its own tick, the sample stays in the chip. */
 if(r==LEO_TOUCH_BUS_ERROR && usable && program==%s && retries<LEO_ACCEL_RETRIES){++retries;++retried;return 5;}
 if(r!=LEO_TOUCH_OK)return fail(r,op,usable,now);
 retries=0;
'''
EDITS = [
    (BUS, ''' uint32_t count=0,status;int r;
 for(;;){
  status=rd(s,LEO_TOUCH_I2C,I2C_STATUS);
''', ''' uint32_t count=0,status;int r;
 /* The limit holds for each wait: time the thread lost before it is not the bus's. */
 s->transfer_start_ns=s->io.now_ns(s->io.cookie);
 for(;;){
  status=rd(s,LEO_TOUCH_I2C,I2C_STATUS);
'''),
    (BUS, '''  status=rd(s,LEO_TOUCH_I2C,I2C_STATUS);
  r=deadline(s,count++);
  if(r!=LEO_TOUCH_OK){diagnostic(s,phase,status);return r;}
''', '''  status=rd(s,LEO_TOUCH_I2C,I2C_STATUS);
  r=deadline(s,count++);
  if(r==LEO_TOUCH_TIMEOUT){
   /* The clock also runs while another thread has the processor. What counts is
    * whether the controller is ready now. */
   uint32_t again=rd(s,LEO_TOUCH_I2C,I2C_STATUS);
   if(!(errors && ((status|again)&ERROR_MASK)) && (again&mask)==want)return LEO_TOUCH_OK;
  }
  if(r!=LEO_TOUCH_OK){diagnostic(s,phase,status);return r;}
'''),
    (BUS, ''' r=write_setup(s);if(r!=LEO_TOUCH_OK)return r;
 wr(s,LEO_TOUCH_I2C,I2C_WRITE,ADDRESS_BYTE|(target<<1)|(reading?1U:0U));
''', ''' r=write_setup(s);if(r!=LEO_TOUCH_OK)return r;
 /* A byte left from a read that was given up must not start the next one. */
 if(rd(s,LEO_TOUCH_I2C,I2C_STATUS)&READ_FULL)(void)rd(s,LEO_TOUCH_I2C,I2C_READ);
 wr(s,LEO_TOUCH_I2C,I2C_WRITE,ADDRESS_BYTE|(target<<1)|(reading?1U:0U));
'''),
    (BUS, ''' uint32_t current=rd(s,LEO_TOUCH_I2C,I2C_STATUS);
 if(current&(BUS_ACTIVE|WRITE_FULL)){
''', ''' uint32_t current=rd(s,LEO_TOUCH_I2C,I2C_STATUS);
 if((current&BUS_ACTIVE) && (current&READ_FULL)){
  /* Given up inside a read: the controller holds the clock until the byte is
   * taken, so end the read first, as recover() does. */
  s->transfer_start_ns=s->io.now_ns(s->io.cookie);
  wr(s,LEO_TOUCH_I2C,I2C_WRITE,LAST_BYTE);(void)rd(s,LEO_TOUCH_I2C,I2C_READ);
  if(wait_status(s,6U,BUS_ACTIVE|WRITE_FULL,0U,0)!=LEO_TOUCH_OK)quarantine_bus(s);
 }else if(current&(BUS_ACTIVE|WRITE_FULL)){
'''),
    (ACC, '#define LEO_ACCEL_SCORE 32U\n', '''#define LEO_ACCEL_SCORE 32U
#define LEO_ACCEL_RETRIES 5U       /* the microP NACKs while busy; HTC Linux asks again after 5 ms, up to 10 times */
static uint32_t leo_accel_pause_ms(unsigned before){return before>=6U?30000U:500U<<before;}
'''),
    (ACC, 'lastPose,busyRun,errors;\n', 'lastPose,busyRun,errors,retries,retried,pauses,paused;\n'),
    (ACC, 'lastPose=busyRun=errors=0;\n', 'lastPose=busyRun=errors=retries=retried=pauses=paused=0;\n'),
    (ACC, 'programCounter=0;programStart=now;}\n', 'programCounter=0;programStart=now;retries=0;}\n'),
    (ACC, '''IOLog("IOS6LEO ACCEL transfer error=%d op=%u arg=%x consecutive=%u score=%u\\n",
  result,(unsigned)op->kind,(unsigned)op->arg,consecutive,score);}
''', '''IOLog("IOS6LEO ACCEL transfer error=%d op=%u arg=%x consecutive=%u score=%u bus=%08x usable=%u\\n",
  result,(unsigned)op->kind,(unsigned)op->arg,consecutive,score,(unsigned)leoAuxBusOwner->state.last_diagnostic,usable?1U:0U);}
'''),
    (ACC, ''' if(!usable || consecutive>=LEO_ACCEL_CONSECUTIVE || score>=LEO_ACCEL_SCORE){
  halted=true;
  IOLog("IOS6LEO ACCEL stopped for this boot (%s); touch keeps the bus\\n",usable?"repeated errors":"bus not usable");
  return 0;
 }
''', PAUSE % ('', 'ACCEL')),
    (ACC, ' if(r!=LEO_TOUCH_OK)return fail(r,op,usable,now);\n', RETRY % 'leoAccelSample'),
    (ACC, 'if(++good>=100U){good=0;if(score)--score;}', 'if(++good>=100U){good=0;pauses=0;if(score)--score;}'),
    (ACC, 'errors=%u map=%u%u%u\\n",\n  ios6leo_accel', 'errors=%u retried=%u pauses=%u map=%u%u%u\\n",\n  ios6leo_accel'),
    (ACC, 'samples,drops,errors,axisMap[0]', 'samples,drops,errors,retried,paused,axisMap[0]'),
    (MAG, ' unsigned samples,drops,errors,errorLogs,searches;\n', ' unsigned samples,drops,errors,errorLogs,searches,retries,retried,pauses,paused;\n'),
    (MAG, ' samples=drops=errors=errorLogs=searches=0;\n', ' samples=drops=errors=errorLogs=searches=retries=retried=pauses=paused=0;\n'),
    (MAG, 'programCounter=0;programStart=now;}\n', 'programCounter=0;programStart=now;retries=0;}\n'),
    (MAG, ''' if(!usable || consecutive>=LEO_ACCEL_CONSECUTIVE || score>=LEO_ACCEL_SCORE){
  halted=true;searchStep=0;
  IOLog("IOS6LEO COMPASS stopped for this boot (%s); touch keeps the bus\\n",usable?"repeated errors":"bus not usable");
  return 0;
 }
''', PAUSE % ('searchStep=0;', 'COMPASS')),
    (MAG, ' if(r!=LEO_TOUCH_OK)return fail(r,op,usable,now);\n', RETRY % 'leoMagSample'),
    (MAG, 'if(++good>=100U){good=0;if(score)--score;}', 'if(++good>=100U){good=0;pauses=0;if(score)--score;}'),
    (MAG, 'errors=%u searches=%u%s\\n', 'errors=%u retried=%u pauses=%u searches=%u%s\\n'),
    (MAG, 'samples,drops,errors,searches,searchStep?', 'samples,drops,errors,retried,paused,searches,searchStep?'),
]


def build(root, undo=False):
    texts = {}
    for name, old, new in reversed(EDITS) if undo else EDITS:
        if name not in texts:
            with open(root + A + name, 'rb') as f:
                texts[name] = f.read()
        t = texts[name]
        end = b'\r\n' if b'\r\n' in t[:3000] else b'\n'
        a, b = (s.encode().replace(b'\n', end) for s in ((new, old) if undo else (old, new)))
        if t.count(a) != 1:
            sys.exit('NOTHING WRITTEN: %s, %d matches for %r' % (name, t.count(a), a[:70]))
        texts[name] = t.replace(a, b)
    return texts


if __name__ == '__main__':
    args = sys.argv[1:] or ['check']
    mode = args.pop(0)
    if mode not in ('check', 'write', 'undo', 'out') or (mode == 'out' and not args):
        sys.exit(__doc__)
    target = args.pop(0) + '\\' if mode == 'out' else None
    root = args[0] if args else W
    texts = build(root, mode == 'undo')
    if mode in ('write', 'undo') and os.path.exists(root + r'\out\BUILD.lock'):
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    if mode != 'check':
        for name, t in texts.items():
            with open((target or root + A) + name, 'wb') as f:
                f.write(t)
    print(mode, 'OK:', ', '.join(texts))
