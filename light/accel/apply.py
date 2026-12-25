"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   accelerometer reads as HTC does them. No argument = only look. For the kernel after B14f.

PROVEN by phone-gl-9.txt (B14d-460, 11:39:57, 283 s with 10 samples a second asked for): 1428 samples, 3101 transfers asked again after
 -4 (NACK), 207 errors (44 a minute), pauses up to 30 s. The bus was free every time (lines high, status 0), no new bus fault.
PROVEN by reading HTC's sources next to ours
 - HTC reads the microP in ONE transfer: command, repeated START, reply. We sent a STOP and then asked again.
   Our light sensor uses HTC's way since 24 Dec: 0 errors in the phone logs gl-7.
 - HTC asks again after every kind of error, up to 10 times. We did so after -4 only, not after -3.
INFERRED: that the NACKs come from the STOP. If not, the old way comes back by itself after 8 failures in a row, and so on in turn.
CHANGES: 1 the reply after a repeated START; 2 -3 is asked again like -4; 3 a read whose bus has gone idle ends after about 4 ms, not 20;
 4 the pause grows to 2 s at most while the bus is fine (was 30 s). No boot argument: a sensor that is on already is repaired.
"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
T, H, ACC = A + 'leo_touch_transport.c', A + 'IOS7LeoTouchTransport.h', A + 'IOS6LeoAccel.h'

EDITS = [
    (T, '  if(r!=LEO_TOUCH_OK){diagnostic(s,phase,status);return r;}\n  /* The IOKit',
     '  if(r!=LEO_TOUCH_OK){diagnostic(s,phase,status);return r;}\n'
     '  /* Waiting for a byte, 4 ms, and the bus is idle: this byte never comes. The 20 ms would only keep touch waiting. */\n'
     '  if(phase==4U&&count>512U&&!(status&(BUS_ACTIVE|READ_FULL))){diagnostic(s,phase,status);return LEO_TOUCH_BUS_ERROR;}\n  /* The IOKit'),
    (T, ' r=auxiliary_read_once(s,0x66U,cmd,data,n);\n',
     ' s->last_diagnostic=0;\n r=s->gsensor_split?auxiliary_read_once(s,0x66U,cmd,data,n):sensor_read_once(s,cmd,data,n,0U);\n'),
    (H, ' uint32_t trace,commands,fault_trace,fault_commands,fault_diagnostic;\n',
     ' uint32_t trace,commands,fault_trace,fault_commands,fault_diagnostic;\n'
     ' uint32_t gsensor_split; /* accelerometer replies: 0 after a repeated START as HTC, 1 after a STOP. IOS6LeoAccel.h changes it */\n'),
    (ACC, ' if(r==LEO_TOUCH_BUS_ERROR && usable && program', ' if((r==LEO_TOUCH_BUS_ERROR || r==LEO_TOUCH_TIMEOUT) && usable && program'),
    (ACC, '  uint32_t rest=leo_accel_pause_ms(pauses);++pauses;++paused;\n',
     '  uint32_t rest=leo_accel_pause_ms(usable && pauses>2U?2U:pauses);++pauses;++paused;\n'
     '  if(usable && consecutive>=LEO_ACCEL_CONSECUTIVE)leoAuxBusOwner->state.gsensor_split^=1U; /* nothing came at all: the other way */\n'),
    (ACC, 'pauses=%u map=%u%u%u\\n",', 'pauses=%u map=%u%u%u reply=%s\\n",'),
    (ACC, 'retried,paused,axisMap[0],axisMap[1],axisMap[2]);', 'retried,paused,axisMap[0],axisMap[1],axisMap[2],leoAuxBusOwner->state.gsensor_split?"split":"htc");'),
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
