"""apply.py [--apply | --undo | --out DIR]   fine flashlight steps in IOS6LeoTorch.cpp of the shared kernel tree. Without an option: check only.
Hold out\\BUILD.lock for --apply / --undo. torch\\src\\ keeps the old file (patch_torch.py --undo is then to be run after our --undo)."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
F = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoTorch.cpp'
EDITS = [
    (' * and register 2 = 4, outputs on, always last. No other value is ever sent.\n',
     ''' * and register 2 = 4, outputs on, always last.
 * Between and below them "steps", 1 .. 23, about 1 dB each (data sheet tables 2 and 5): register 3 = 15, 8 or 4 with register 0 = 15 .. 5.
 * 0.8 % up to the 10 % of level 3, which stays the highest. Level 1, 2, 3 = step 6, 12, 23. No other value is ever sent.
'''),
    (' * { level = 0..3 }; its property',
     ' * { level = 0..3 }, with { level, step = 1..23 } the step counts (level 0 = off); properties "step", "steps"; its property'),
    ('static volatile unsigned torchLevel;', 'static volatile unsigned torchLevel;static unsigned torchStep;'),
    (' torchService->setProperty("level",torchLevel,32);\n',
     ' torchService->setProperty("level",torchLevel,32);torchService->setProperty("step",torchStep,32);\n'),
    (' torchLevel=0;thread_call_cancel', ' torchLevel=0;torchStep=0;thread_call_cancel'),
    ('static uint32_t minutesFor(unsigned level){return level>=3U?5U:10U;}\n',
     '''enum{STEPS=23,STEP_LOW=6,STEP_MEDIUM=12};
static uint32_t minutesFor(unsigned step){return step>STEP_MEDIUM?5U:10U;}
static unsigned ratioOf(unsigned step){return step<STEP_LOW?15U:step<STEP_MEDIUM?8U:step<STEPS?4U:1U;}
static unsigned shareOf(unsigned step){return step<STEP_LOW?16U-step:step<STEP_MEDIUM?21U-step:step<STEPS?27U-step:15U;}
static unsigned levelOf(unsigned step){return !step?0U:step<9U?1U:step<18U?2U:3U;}
/* While it is lit, without going dark. Never more on the way than the brighter of the two: up = register 0 first, down = register 3 first. */
static bool moveTo(unsigned step){
 unsigned ratio=ratioOf(step),share=shareOf(step);bool up=step>torchStep;
 bool newRatio=ratio!=ratioOf(torchStep),newShare=share!=shareOf(torchStep);
 if(!up&&newRatio&&!chipWrite(3U,ratio))return false;
 if(newShare&&!chipWrite(0U,share))return false;
 return !up||!newRatio||chipWrite(3U,ratio);
}
'''),
    ('static IOReturn setLocked(unsigned level){\n static const uint8_t ratio[4]={0,8,4,1};\n if(level>3U)return kIOReturnBadArgument;\n',
     'static IOReturn setLocked(unsigned step,bool move){\n if(step>STEPS)return kIOReturnBadArgument;\n const unsigned level=levelOf(step);\n'),
    (' if(level&&level==torchLevel)return', ' if(step&&step==torchStep)return'),
    (''' offLocked();
 if(!level)return kIOReturnSuccess;
 if(!chipWrite(3U,ratio[level])||!chipWrite(0U,15U)||!chipWrite(2U,4U)){''',
     ''' move=move&&step&&torchStep;
 if(!move)offLocked();
 if(!level)return kIOReturnSuccess;
 if(move?!moveTo(step):!chipWrite(3U,ratioOf(step))||!chipWrite(0U,shareOf(step))||!chipWrite(2U,4U)){'''),
    ('(uint64_t)minutesFor(level)', '(uint64_t)minutesFor(step)'),
    ('torchLevel=level;++torchSets;', 'torchLevel=level;torchStep=step;++torchSets;'),
    ('''static IOReturn torchSet(unsigned level){
 if(!torchLock)return kIOReturnNotReady;
 IOLockLock(torchLock);IOReturn r=setLocked(level);''',
     '''static IOReturn torchSetStep(unsigned step,bool move){
 if(!torchLock)return kIOReturnNotReady;
 IOLockLock(torchLock);IOReturn r=setLocked(step,move);'''),
    ('static void checkLocked(void){\n',
     '''static IOReturn torchSet(unsigned level){
 static const uint8_t steps[4]={0,STEP_LOW,STEP_MEDIUM,STEPS};
 return level>3U?kIOReturnBadArgument:torchSetStep(steps[level],false);
}
static void checkLocked(void){
'''),
    (''' OSNumber *number=OSDynamicCast(OSNumber,properties);
 if(OSDictionary *d=OSDynamicCast(OSDictionary,properties))number=OSDynamicCast(OSNumber,d->getObject("level"));
''', ''' OSNumber *number=OSDynamicCast(OSNumber,properties);
 if(OSDictionary *d=OSDynamicCast(OSDictionary,properties)){
  number=OSDynamicCast(OSNumber,d->getObject("level"));
  OSNumber *step=OSDynamicCast(OSNumber,d->getObject("step"));
  if(step&&number&&number->unsigned32BitValue())return step->unsigned32BitValue()?torchSetStep(step->unsigned32BitValue(),true):kIOReturnBadArgument;
 }
'''),
    ('s->setProperty("levels",3ULL,32);', 's->setProperty("levels",3ULL,32);s->setProperty("step",0ULL,32);s->setProperty("steps",(unsigned long long)STEPS,32);'),
]


def patched(data, undo=False):
    crlf = b'\r\n' in data
    for old, new in (EDITS[::-1] if undo else EDITS):
        a, b = (new, old) if undo else (old, new)
        a, b = a.encode(), b.encode()
        if crlf:
            a, b = a.replace(b'\n', b'\r\n'), b.replace(b'\n', b'\r\n')
        if data.count(a) != 1:
            sys.exit('MATCHES %d TIMES %r; nothing written' % (data.count(a), a[:70]))
        data = data.replace(a, b)
    return data


if __name__ == '__main__':
    undo = '--undo' in sys.argv
    old = open(F, 'rb').read()
    new = patched(old, undo)
    assert patched(new, not undo) == old
    print('all', len(EDITS), 'places match')
    if '--out' in sys.argv:
        d = sys.argv[sys.argv.index('--out') + 1]
        os.makedirs(d, exist_ok=True)
        open(d + r'\IOS6LeoTorch.cpp', 'wb').write(new)
    if undo or '--apply' in sys.argv:
        open(F, 'wb').write(new)
        print('UNDONE' if undo else 'APPLIED')
