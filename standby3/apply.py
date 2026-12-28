"""apply.py [write [night|rest] | undo [night|rest] | out DIR]   standby, third part (28 Dec 2026). No word = look only, nothing is written.
night  each time the screen comes on after 5 minutes or more in the dark the kernel writes the lines "LEONIGHT ..." by itself: how long, processor
       asleep, wake-ups, battery before and after, our own drivers by name and the ten programs that ran most. At every level of the option, also
       off. Serial line: `standby night` shows the last twelve again (only reads).
rest   saving level Low or higher: cable out = the photo-import thread looks once a second instead of five times; screen dark = the storage thread
       once a second instead of twice.
No boot word. The two parts can be put in and taken out singly; the line that both need stays until both are out."""
import os
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
X = os.path.normpath(os.path.join(HERE, '..', 'xnu-hd2', 'xnu'))
A = os.path.join(X, 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform')
SB, PTP, PER = (os.path.join(A, n) for n in ('IOS6LeoStandby.h', 'IOS6LeoPtp.h', 'IOS6LeoPersist.h'))
TASK = os.path.join(X, 'osfmk', 'kern', 'task.c')


def inc(name):
    with open(os.path.join(HERE, name), encoding='utf-8', newline='') as f:
        return f.read().replace('\r\n', '\n')


TICK = '/* From the key timer, every 20 or 40 ms, thread context, no lock held. */\n'
HOLD = '/*\n *\ttask_wait_locked:\n'
BOTH = [
    (SB, 'LEO_SB_LOG_SIZE=96,LEO_SB_POLLERS=5};', 'LEO_SB_LOG_SIZE=96,LEO_SB_POLLERS=7};'),
    (SB, ' if(!leoSbMask||who>=LEO_SB_POLLERS||(who&&!leoSbDark))return ms;\n uint32_t steps=leo_sb_steps();\n if(leoSbDark)++leoSbPolls[who];\n',
     ' if(who>=LEO_SB_POLLERS)return ms;\n if(ios6leo_sb_active)++leoSbPolls[who];                       /* the screen is dark */\n'
     ' if(!leoSbMask||(who&&who!=5U&&!leoSbDark))return ms;\n uint32_t steps=leo_sb_steps();\n'),
    (SB, ' * 0 USB serial, 1 keys, 2 touch, 3 Wi-Fi, 4 SD log. No lock, no wait. */\n',
     ' * 0 USB serial, 1 keys, 2 touch, 3 Wi-Fi, 4 SD log, 5 photo import, 6 storage. No lock, no wait. */\n'),
]
PARTS = {
    'night': [
        (TASK, HOLD, inc('task.inc') + HOLD),
        (SB, TICK, inc('night.inc') + TICK),
        (SB, ' if(leoOtOn)leo_ot_look();\n', ' if(leoOtOn)leo_ot_look();\n leo_night_tick();\n'),
        (SB, 'ios6leo_sb_idle_ms=0;ios6leo_sb_active=dark?1U:0U;}', 'ios6leo_sb_idle_ms=0;if(!leoNightReady)ios6leo_sb_active=dark?1U:0U;}'),
        (SB, ' if(!leoSbMask||!leoSbLock)return;\n uint64_t idle[4];uint32_t timer[16];ios6leo_sb_idle_stats(idle);',
         ' leoNightMv=mv;leoNightAcr=acr;OSMemoryBarrier();leoNightGaugeNs=ns;\n if(!leoSbMask||!leoSbLock)return;\n uint64_t idle[4];uint32_t timer[16];ios6leo_sb_idle_stats(idle);'),
        (SB, ' if(leoSbLock)leo_sb_set(mask);\n', ' if(leoSbLock)leo_sb_set(mask);\n leo_night_start();\n'),
        (SB, ' if(!strncmp(rest,"times",5)){\n',
         ' if(!strncmp(rest,"night",5)){\n'
         '  const unsigned count=leoNightCount;if(!count)emit("standby night: no 5 minutes in the dark since the start\\n");\n'
         '  for(unsigned i=count>LEO_NIGHT_KEPT?count-LEO_NIGHT_KEPT:0;i<count;i++)leo_night_say(&leoNights[i%LEO_NIGHT_KEPT],i+1U,emit);\n'
         '  return;\n }\n if(!strncmp(rest,"times",5)){\n'),
        (SB, '/* `standby`, `standby log`, ', '/* `standby`, `standby night`, `standby log`, '),
        (SB, 'static void leo_sb_start(void)\n', 'static void leo_night_start(void);\nstatic void leo_sb_start(void)\n'),
    ],
    'rest': [
        (SB, ' case 3:return steps&LEO_SB_WIFI?leoSbWifiMs:ms;\n',
         ' case 3:return steps&LEO_SB_WIFI?leoSbWifiMs:ms;\n case 5:return (steps&LEO_SB_USB)&&leoSbCable==0U?1000U:ms; /* without a cable nobody asks */\n'
         ' case 6:return steps&LEO_SB_LOG?1000U:ms;\n'),
        (PTP, 'IOSleep(!ptpLive?200:', 'IOSleep(!ptpLive?ios6leo_sb_wait(5,200):'),
        (PER, 'unsigned tick=0;uint64_t seen=0;\n', 'unsigned tick=120;uint64_t seen=0;\n'),
        (PER, '  if(b&&!(tick++%120U)&&f->persist->p.writes!=seen){seen=f->persist->p.writes;f->persistCount(b);}\n  IOSleep(500);\n',
         '  if(b&&tick>=120U){tick=0;if(f->persist->p.writes!=seen){seen=f->persist->p.writes;f->persistCount(b);}}\n'
         '  const uint32_t nap=ios6leo_sb_wait(6,500);tick+=nap/500U;IOSleep(nap);\n'),
        (PER, 'extern "C" int ios6leo_display_is_dark(void);\n',
         'extern "C" int ios6leo_display_is_dark(void);\nextern "C" uint32_t ios6leo_sb_wait(unsigned who,uint32_t ms); /* IOS6LeoStandby.h */\n'),
    ],
}


def run(words):
    what = words[0] if words else ''
    if what not in ('', 'write', 'undo', 'out'):
        sys.exit(__doc__)
    parts = [w for w in words[1:] if w in PARTS] or list(PARTS)
    raw = {}

    def text(path):
        if path not in raw:
            with open(path, 'rb') as f:
                raw[path] = f.read()
        return raw[path].decode('latin1').replace('\r\n', '\n')
    here = {p: text(PARTS[p][1][0]).count(PARTS[p][1][2]) == 1 for p in PARTS}
    both = 'LEO_SB_POLLERS=7' in text(SB)
    todo = [e for p in PARTS if p in parts for e in PARTS[p]]
    if what == 'undo':
        if all(p in parts or not here[p] for p in PARTS):
            todo = BOTH + todo
    elif not both:
        todo = BOTH + todo
    new = {}
    for path, old, put in reversed(todo) if what == 'undo' else todo:
        a, b = (put, old) if what == 'undo' else (old, put)
        t = new.get(path) or text(path)
        if t.count(a) != 1:
            sys.exit('NOTHING WRITTEN: %s: found %d times: %.90r' % (os.path.basename(path), t.count(a), a))
        new[path] = t.replace(a, b)
    print('all %d places found in %d files (%s)' % (len(todo), len(new), ' + '.join(parts)))
    if what:
        for path, t in new.items():
            to = os.path.join(words[1], os.path.basename(path)) if what == 'out' else path
            with open(to, 'wb') as f:
                f.write((t.replace('\n', '\r\n') if b'\r\n' in raw[path] else t).encode('latin1'))
        print({'write': 'WRITTEN', 'undo': 'UNDONE', 'out': 'copies made'}[what])


if __name__ == '__main__':
    run(sys.argv[1:])
