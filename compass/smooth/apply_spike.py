"""apply_spike.py [write [my-lock] | undo [my-lock] | out DIR]   one single impossible value of the compass is left out. Without a word: check only.
Changes only IOS6LeoCompass.h, for the build after B25. No boot word, 20 bytes more per service. Refuses while out\\BUILD.lock exists.

locationd takes the mean of 5 values first, so one value 80 uT off turns the shown heading by up to 20 degrees (sim.py's filter). Between two
values lie 25 ms. The earth's field is about 40 uT: for 30 uT on one axis the phone would have to turn 44 degrees in that time. So a value
that far from the last one is held back once; if the next one is far away too, it is true (a magnet) and is passed on."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COM = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoCompass.h'
EDITS = [
    ('LEO_MAG_STEP_UT=16,', 'LEO_MAG_STEP_UT=16,LEO_MAG_SPIKE=30,'),
    (' int32_t shown[3];\n', ' int32_t shown[3];\n int32_t last[3];uint64_t lastAt;bool doubted;unsigned spikes; /* one impossible value alone is left out */\n'),
    (' bzero(&taken,sizeof(taken));\n', ' bzero(&taken,sizeof(taken));\n for(unsigned i=0;i<3;i++)last[i]=0;lastAt=0;doubted=false;spikes=0;\n'),
    ('-bias[i];\n leo_accel_map(axisMap,field,v);\n', '''-bias[i];
 /* 25 ms after the last value no hand has turned the earth's field this far. Two in a row are true. */
 if(!leoFakeTilt){
  bool far=false;
  for(unsigned i=0;i<3;i++){int32_t d=field[i]-last[i];if(d>LEO_MAG_SPIKE||d<-LEO_MAG_SPIKE)far=true;}
  if(far && !doubted && lastAt && now-lastAt<60ULL*LEO_ACCEL_MS){
   doubted=true;if(++spikes<=4U)IOLog("IOS6LEO COMPASS value left out: %d,%d,%d after %d,%d,%d\\n",(int)field[0],(int)field[1],(int)field[2],(int)last[0],(int)last[1],(int)last[2]);
   return;
  }
  doubted=false;lastAt=now;for(unsigned i=0;i<3;i++)last[i]=field[i];
 }
 leo_accel_map(axisMap,field,v);
'''),
]


def main(args):
    undo = args[:1] == ['undo']
    with open(COM, 'rb') as f:
        t = f.read()
    end = b'\r\n' if b'\r\n' in t else b'\n'
    for old, new in reversed(EDITS) if undo else EDITS:
        a, b = (x.encode().replace(b'\n', end) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            sys.exit('NOTHING WRITTEN: no single match for %r' % old[:60])
        t = t.replace(a, b)
    print('all places found')
    if args[:1] == ['out']:
        with open(os.path.join(args[1], os.path.basename(COM)), 'wb') as f:
            f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        with open(COM, 'wb') as f:
            f.write(t)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main(sys.argv[1:])