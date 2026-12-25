"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   smooth automatic brightness, on top of the B14f tree. No argument = only look.

leo_als=3   new: the driver follows the light itself. 0, 1 and 2 stay as they were.
serial: `light auto` shows it, `light auto on` / `light auto off` switch it until the next boot.

PROVEN (read in Backlight.plugin and IOKit of 6.1.6): this plug-in only makes the screen brighter while it is on; the lower limit is -1.
PROVEN (phone-gl-9.txt): Settings switched off and on gives brightness 512 and 494 with the interval left at 5.5 s, so the interval does not
 tell the switch; both numbers are what the curve read from IOKit gives.
LIMIT: the microP has ten lamp levels (HTC writes level<<4). A fade is one level after the other, 0.14 s up, 0.36 s down."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
B, T, L, SER = A + 'IOS7LeoBacklight.cpp', A + 'IOS7LeoHIDTouch.cpp', A + 'IOS6LeoLight.h', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
NEW, NEW_SRC = A + 'leo_auto_light.h', HERE + r'\src\leo_auto_light.h'

EDITS = [
    # ---- the lamp alone, one transfer
    (T, ' int setHardwareBacklight(uint32_t);\n', ' int setHardwareBacklight(uint32_t);\n int setHardwareStep(uint32_t);\n'),
    (T, 'int IOHIDEventService::readHardwareGauge(uint8_t *status,uint8_t *raw)\n',
     '''/* Only the level of a lamp that is lit already: one transfer, not three. */
int IOHIDEventService::setHardwareStep(uint32_t level)
{
 if(buttons || !level || level>1024U)return LEO_TOUCH_ARGUMENT;
 uint8_t manual=(uint8_t)(leo_backlight_step(level)<<4);
 IOLockLock(lock);int r=micropWrite(this,0x22,&manual,1);publishSnapshot();IOLockUnlock(lock);
 return r;
}
int IOHIDEventService::readHardwareGauge(uint8_t *status,uint8_t *raw)
'''),
    (T, 'extern "C" int ios6leo_hardware_gauge(uint8_t *status,uint8_t *raw)\n',
     '''extern "C" int ios6leo_hardware_backlight_step(uint32_t level)
{return leoAuxBusOwner?leoAuxBusOwner->setHardwareStep(level):LEO_TOUCH_NOT_READY;}
extern "C" int ios6leo_hardware_gauge(uint8_t *status,uint8_t *raw)
'''),

    # ---- the backlight
    (B, 'extern "C" int ios6leo_hardware_backlight(uint32_t level);\n',
     '''#include "leo_auto_light.h"

extern "C" int ios6leo_hardware_backlight(uint32_t level);
extern "C" int ios6leo_hardware_backlight_step(uint32_t level);
extern "C" {volatile uint32_t ios6leo_auto_on;} /* leo_als=3, IOS6LeoLight.h */
'''),
    (B, '    unsigned levelRetries,levelRetryTicks,offWait;\npublic:\n',
     '''    unsigned levelRetries,levelRetryTicks,offWait;
    /* leo_als=3. Without it wantedLevel() is requestedLevel and nothing fades. */
    LeoAutoLight autoLight;unsigned fadeTicks,fadeWrites;
    uint32_t wantedLevel(void) const {return ios6leo_auto_on?leo_auto_output(&autoLight):requestedLevel;}
    bool fades(void) const {return ios6leo_auto_on&&appliedKnown&&appliedLevel;}
    void fadeTick(void);
public:
    uint32_t autoSample(int32_t raw,uint32_t nowMS);
    void autoText(char *out,unsigned cap);
'''),
    (B, '    levelRetries=levelRetryTicks=blankTicks=offWait=0;\n',
     '    levelRetries=levelRetryTicks=blankTicks=offWait=0;\n    bzero(&autoLight,sizeof(autoLight));fadeTicks=fadeWrites=0;\n'),
    (B, '''        requestedLevel=requestedValue;requestedKnown=true;
        if(!requestedValue)physicalBlank=false; /* native off acknowledgement */
        uint32_t value=displayOn&&!physicalBlank?requestedValue:0;
''', '''        requestedLevel=requestedValue;requestedKnown=true;
        if(levelAlias){autoLight.slider=(uint32_t)levelAlias->unsigned64BitValue();autoLight.sliderKnown=1;}
        leo_auto_request(&autoLight,requestedValue);
        if(!requestedValue)physicalBlank=false; /* native off acknowledgement */
        uint32_t value=displayOn&&!physicalBlank?wantedLevel():0;
        if(value&&!appliedLevel)leo_auto_wake(&autoLight);
        /* The slider comes with FadePeriod 0 and is followed at once; the rest fades in fadeTick. */
        OSNumber *fade=OSDynamicCast(OSNumber,dict->getObject("FadePeriod"));
        bool later=value&&!physicalBlank&&fades()&&fade&&fade->unsigned64BitValue();
'''),
    (B, '        if(!physicalBlank && (!appliedKnown || appliedLevel!=value)){\n            ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=value;\n',
     '        if(!later && !physicalBlank && (!appliedKnown || appliedLevel!=value)){\n            ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=value;\n'),
    (B, '    uint32_t value=state?requestedLevel:0;\n',
     '    uint32_t value=state?wantedLevel():0;\n    if(value&&!appliedLevel)leo_auto_wake(&autoLight);\n'),
    (B, 'void IOS7LeoBacklight::retryPhysicalBlank()\n{\n    if(!IOLockTryLock(hardwareLock))return;\n',
     '''/* Every 20 ms, hardwareLock held: one lamp step nearer to the wanted level. */
void IOS7LeoBacklight::fadeTick(void)
{
    if(!fades()||!displayOn||physicalBlank||!requestedLevel)return;
    uint32_t want=wantedLevel(),now=leo_backlight_step(appliedLevel),goal=leo_backlight_step(want);
    if(now==goal){appliedLevel=want;fadeTicks=LEO_AUTO_FADE_DOWN;return;} /* the next change begins at once */
    if(++fadeTicks<(unsigned)(goal>now?LEO_AUTO_FADE_UP:LEO_AUTO_FADE_DOWN))return;
    fadeTicks=0;now=goal>now?now+1U:now-1U;
    uint32_t level=now==goal?want:leo_auto_middle(now);
    ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=level;
    int result=ios6leo_hardware_backlight_step(level);
    powerObservation.last_hardware_result=result;++fadeWrites;
    if(result){++powerObservation.hardware_errors;appliedKnown=false;} /* the retry below writes everything again */
    else appliedLevel=level;
}
/* A reading of the light sensor, -1 = it gives none. Takes no bus. Answer: ms until the next. */
uint32_t IOS7LeoBacklight::autoSample(int32_t raw,uint32_t nowMS)
{
    uint32_t next=LEO_AUTO_REST_MS;
    IOLockLock(hardwareLock);
    if(raw<0)leo_auto_lost(&autoLight);
    else if(displayOn&&!physicalBlank)next=leo_auto_sample(&autoLight,(uint32_t)raw,nowMS,leo_backlight_step);
    IOLockUnlock(hardwareLock);
    return next;
}
void IOS7LeoBacklight::autoText(char *out,unsigned cap)
{
    IOLockLock(hardwareLock);
    snprintf(out,cap,"auto: driver=%u switch=%u slider=%u ios=%u ambient=%u of 1024 wanted=%u applied=%u step=%u brighter=%u darker=%u steps-written=%u\\n",
        (unsigned)ios6leo_auto_on,(unsigned)autoLight.on,(unsigned)autoLight.slider,(unsigned)requestedLevel,(unsigned)autoLight.ambient,(unsigned)wantedLevel(),
        (unsigned)appliedLevel,(unsigned)leo_backlight_step(appliedLevel),(unsigned)autoLight.brighter,(unsigned)autoLight.darker,fadeWrites);
    IOLockUnlock(hardwareLock);
}
void IOS7LeoBacklight::retryPhysicalBlank()
{
    if(!IOLockTryLock(hardwareLock))return;
    fadeTick();
'''),
    (B, '''       (!appliedKnown || appliedLevel!=requestedLevel) && !levelRetries)
''', '''       (!appliedKnown || (!fades() && appliedLevel!=wantedLevel())) && !levelRetries)
'''),
    (B, '''           (!appliedKnown || appliedLevel!=requestedLevel)){
            if(++levelRetryTicks>=LEO_LEVEL_RETRY_TICKS){
                levelRetryTicks=0;--levelRetries;
                ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=requestedLevel;
                int result=ios6leo_hardware_backlight(requestedLevel);
''', '''           (!appliedKnown || (!fades() && appliedLevel!=wantedLevel()))){
            if(++levelRetryTicks>=LEO_LEVEL_RETRY_TICKS){
                const uint32_t want=wantedLevel();
                levelRetryTicks=0;--levelRetries;
                ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=want;
                int result=ios6leo_hardware_backlight(want);
'''),
    (B, '                else{appliedLevel=requestedLevel;appliedKnown=true;levelRetries=0;}\n',
     '                else{appliedLevel=want;appliedKnown=true;levelRetries=0;}\n'),
    (B, 'extern "C" IOReturn ios6leo_display_power(uint32_t state)\n',
     '''extern "C" uint32_t ios6leo_auto_sample(int32_t raw,uint32_t nowMS)
{return leoBacklightController?leoBacklightController->autoSample(raw,nowMS):(uint32_t)LEO_AUTO_REST_MS;}
extern "C" void ios6leo_auto_text(char *out,unsigned cap)
{if(leoBacklightController)leoBacklightController->autoText(out,cap);else snprintf(out,cap,"auto: no backlight\\n");}
extern "C" IOReturn ios6leo_display_power(uint32_t state)
'''),

    # ---- the sensor
    (L, ' *  leo_prox=1  publish the proximity sensor\n',
     ' *  leo_als=3   the backlight driver gets them and does the automatic brightness (leo_auto_light.h);\n'
     ' *              iOS hears "full sun", once it is known that the sensor works\n *  leo_prox=1  publish the proximity sensor\n'),
    (L, '#include "leo_light_look.h"\n',
     '#include "leo_light_look.h"\nextern "C" volatile uint32_t ios6leo_auto_on; /* these three: IOS7LeoBacklight.cpp */\n'
     'extern "C" uint32_t ios6leo_auto_sample(int32_t raw,uint32_t nowMS);\nextern "C" void ios6leo_auto_text(char *out,unsigned cap);\n'
     'enum {LEO_LIGHT_SUN=10240,LEO_LIGHT_SUN_AGAIN_S=30};\n'),
    (L, ' unsigned consecutive,tries,retried,events,drops;\n', ' unsigned consecutive,tries,retried,events,drops,told;uint32_t nextMS;uint64_t toldAt;\n'),
    (L, 'consecutive=tries=retried=events=drops=0;\n', 'consecutive=tries=retried=events=drops=0;\n told=0;nextMS=LEO_LIGHT_MS;toldAt=0;\n'),
    (L, ' void sendProximity(uint32_t near);\n', ' void sendProximity(uint32_t near);\n bool sendLight(uint32_t lux);\n void followLight(uint64_t now);\n'),
    (L, 'if(changed){sent=false;firstSamples=0;', 'if(changed){sent=false;firstSamples=told=0;'),
    (L, 'void IOS6LeoLightService::deliver(uint64_t now)\n{\n',
     '''bool IOS6LeoLightService::sendLight(uint32_t lux)
{
 LeoLightPacket p;bzero(&p,sizeof(p));
 p.timeStamp=mach_absolute_time();p.eventCount=1;p.size=56;p.type=12;p.sender=getRegistryEntryID();
 p.level=lux;p.channel[0]=raw;
 if(!queue->enqueue(&p,sizeof(p))){++drops;return false;}
 reported=lux;sent=true;++events;return true;
}
/* leo_als=3. Backlight.plugin takes "full sun" over once and keeps it; said again now
 * and then in case backboardd was started anew. No bus traffic. */
void IOS6LeoLightService::followLight(uint64_t now)
{
 nextMS=LEO_LIGHT_MS;
 if(!opened||!intervalUS||!trusted)return;
 nextMS=ios6leo_auto_sample((int32_t)raw,(uint32_t)(now/1000000ULL));
 if((told<3U||now-toldAt>=LEO_LIGHT_SUN_AGAIN_S*1000000000ULL)&&sendLight(LEO_LIGHT_SUN)){++told;toldAt=now;}
}
void IOS6LeoLightService::deliver(uint64_t now)
{
'''),
    (L, '  if(!opened||!intervalUS||!leoLightToIos||!trusted){firstSamples=0;return;}\n',
     '  if(ios6leo_auto_on){followLight(now);return;}\n  nextMS=LEO_LIGHT_MS;\n  if(!opened||!intervalUS||!leoLightToIos||!trusted){firstSamples=0;return;}\n'),
    (L, '''  LeoLightPacket p;bzero(&p,sizeof(p));
  p.timeStamp=mach_absolute_time();p.eventCount=1;p.size=56;p.type=12;p.sender=getRegistryEntryID();
  p.level=lux;p.channel[0]=raw;
  if(!queue->enqueue(&p,sizeof(p))){++drops;return;}
  reported=lux;pendingChange=0;pendingSide=0;sent=true;++events;
''', '''  if(!sendLight(lux))return;
  pendingChange=0;pendingSide=0;
'''),
    (L, '  if(prox&&reported)sendProximity(0); /* never leave the screen held off */\n',
     '  if(prox&&reported)sendProximity(0); /* never leave the screen held off */\n  if(!prox&&ios6leo_auto_on)(void)ios6leo_auto_sample(-1,0);\n'),
    (L, 'next=prox?LEO_PROX_MS:LEO_LIGHT_MS;}\n', 'next=prox?(uint32_t)LEO_PROX_MS:nextMS;}\n'),
    (L, ' else if(!which&&leo_light_word(rest,"way")', ''' else if(!which&&leo_light_word(rest,"auto")){
  rest+=4;while(*rest==' ')rest++;
  if(*rest&&leo_light_word(rest,"on"))ios6leo_auto_on=1;
  else if(*rest&&leo_light_word(rest,"off"))ios6leo_auto_on=0;
  else if(*rest){emit("usage: light auto [on|off]\\n");return;}
  ios6leo_auto_text(text,sizeof(text));
  for(char *p=text;*p;){char line[100];unsigned n=0;while(*p&&n<sizeof(line)-1U)line[n++]=*p++;line[n]=0;emit(line);}
  return;
 }
 else if(!which&&leo_light_word(rest,"way")'''),
    (L, 'light [read|test|on|off|way 0..2]', 'light [read|test|on|off|auto|way 0..2]'),
    (L, '  if(!i&&enabled==2)leoLightToIos=1;\n', '  if(!i&&enabled==2)leoLightToIos=1;\n  if(!i&&enabled==3)ios6leo_auto_on=1;\n'),
    (SER, 'light [read|test|on|off|way N]', 'light [read|test|on|off|auto|way N]'),
]


def data(path):
    with open(path, 'rb') as f:
        return f.read()


def build(undo=False):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            texts[path] = data(path)
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1:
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
    if os.path.exists(NEW) != undo or undo and data(NEW) != data(NEW_SRC):
        sys.exit('NOTHING WRITTEN: leo_auto_light.h in the tree is not as expected')
    texts = build(undo)
    if not undo:
        texts[NEW] = data(NEW_SRC)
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
        if undo:
            os.remove(NEW)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()