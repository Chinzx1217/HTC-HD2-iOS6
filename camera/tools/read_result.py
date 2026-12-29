"""read_result.py card G:        the record of the camera test on the memory card (one sector of ios6\\HD2SAVE.BIN, 32 bytes). Works with the phone off or in Mass Storage.
read_result.py usb COM7 [full]   everything, while iOS runs with the cable: state, this start's log and the end of the start before (kept in RAM only:
                                 a restart keeps it, taking the battery out most likely loses it; then only the card knows).
                                 full: also the last test picture, for full2png.py; only as long as the test page is still open on the phone.
read_result.py log FILE          explains a serial log that is already saved.
Only reads: no camera command, nothing is started, nothing is written to the card or the phone. Logs go to camera\\out and stay on this PC.
What the card knows: at which step the phone stood still, and whether a picture has passed and with which polarity.
From B25 on also how the last use of the app went: pictures per second, copy time, overflows, restarts, why it ended.
Why a step failed is NOT on the card: that is in the log (usb) and in the words under the list on the test page."""
import os
import re
import struct
import sys
import time

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'out')
STEP = {0: 'none', 1: 'camera chip', 2: 'power and clocks', 3: 'picture signal (count)', 4: 'test picture (raw)', 5: 'Camera app'}
WHY = ['-', 'chip does not answer', 'power or clock not confirmed, picture part not touched', 'picture part does not answer', 'sensor sends no pixel clock',
       'no picture signal', 'no finished picture', 'picture damaged', 'not enough memory in one piece', 'restart needed']
RESULT = ['never', 'runs', 'PASSED', 'FAILED', 'left']


def record(b):
    """32 bytes -> text"""
    magic, version, runs, stopped, passed, edge, keep, check = struct.unpack('<8I', b)
    if magic != 0x54534343:
        return 'no record: the test page has never started a step on this card (or it was overwritten by settings)'
    h = 2166136261
    for x in b[:28]:
        h = (h ^ x) * 16777619 & 0xffffffff
    if h != check or version != 1 or runs > 5 or stopped > 5 or edge > 3:
        return 'a record is there but damaged: %s' % b.hex()
    out = []
    if runs:
        out.append('STOOD STILL (or lost power) in: %s' % STEP[runs])
    if stopped:
        out.append('stood still in an earlier start in: %s' % STEP[stopped])
    out.append('a test picture PASSED, polarity %d%s' % (edge, '' if keep else '; the app opens only until the restart') if passed else 'no test picture has passed')
    if not runs and not stopped:
        out.append('no step stood still')
    return '\n'.join(out)


END = {0: 'none', 1: 'closed by the user or the app', 2: 'the app took no pictures for 3 s', 3: 'no pictures came', 4: 'bus fault, violation or damaged guard', 5: 'did not start',
       6: 'screen off', 7: 'the bus interface did not stop'}


def nl13(step, bus):
    return '\n  start (next13): came as far as %s, memory %s, failed sensor access %s' % (
        ('nothing', 'chip found', 'clocks on', 'picture part answers', 'sensor sends pictures')[min(step & 255, 4)], 'MISSING in one piece' if step & 256 else 'ok',
        'register %04x result -%d' % (bus >> 8, bus & 255) if bus else 'none')


def last(b):
    """108 bytes behind the record, 64 of them from next9 (B25) on, the rest next11: how the Camera app's last use went"""
    m, why, pictures, dropped, over, errors, blocks, wholes, irq, bus, most, all_us, ms, fast, path, photo = struct.unpack('<16I', b[:64])
    proof = struct.unpack('<11i', b[64:108])
    if m != 0x4c4d4143:
        return 'last use of the app: not written down (kernels before B25 do not)'
    n = pictures + dropped
    step, bus = struct.unpack('<2I', b[108:116])            # next13 (B27) on
    return (('last use of the app: ended because %s\n  %u pictures handed over, %u dropped, %.1f s, %.1f pictures/s\n  copy per picture: mean %.1f ms, longest %.1f ms, %s memory\n'
            '  overflows %u, bus errors/violations %u, block started again %u times, whole camera started %u times, irq %08x bus %08x'
            % (END.get(why, why), pictures, dropped, ms / 1000, pictures * 1000 / ms if ms else 0, all_us / n / 1000 if n else 0, most / 1000, {0: 'uncached', 4: 'uncached (the cached path gave no good picture)'}.get(fast, 'cached'), over, errors, blocks, wholes, irq, bus)
            + '\n  preview %s, last photo %s%s' % ('from the chip, whole view' if path == 1 else 'raw, the middle, as in B25', {0: 'none taken', 1: '648x480', 3: '1296x972', 4: '2592x1944'}.get(photo & 15, photo & 15),
                                                 ', larger ones that failed: %d' % (photo >> 4) if photo >> 4 else '')
            + '\n  comparison (next11): %s, likeness %d of 100, sums %s, irq %08x, pictures and empty rows %08x' % (
                {0: 'not judged', 1: 'GOOD', 2: 'REFUSED'}.get(proof[0], proof[0]), proof[1], proof[2:9], proof[9] & 0xffffffff, proof[10] & 0xffffffff))
            + (nl13(step, bus) if step | bus else ''))


def card(target):
    t = target.rstrip('\\')
    p = next((x for x in ([t + r'\ios6\HD2SAVE.BIN', t + r'\HD2SAVE.BIN'] if len(t) == 2 else [t]) if os.path.isfile(x)), None)
    if not p:
        sys.exit('no HD2SAVE.BIN there')
    n = os.path.getsize(p) // 512
    if n < 64:
        sys.exit('HD2SAVE.BIN is too small')
    with open(p, 'rb') as f:
        f.seek((n - 3) * 512)
        b = f.read(192)
    print(record(b[:32]))
    print(last(b[64:]))


def explain(text):
    text = text.replace('\r', '')
    now, _, before = text.partition('---- previous boot')
    for name, part in (('this start', now), ('the start before', before)):
        seen, had = [], set()
        for m in re.finditer(r'(?:IOS6LEO CAMERA|leo-camera:|HD2Camera:) ?[^\n]*|camera found=[^\n]*|camera result=[^\n]*', part):
            if m[0] not in had:                                     # the console says some lines twice
                had.add(m[0])
                seen.append(m[0])
        if seen:
            print('== %s' % name)
        for x in seen:
            m = re.search(r'test: step (\d) result (\d) reason (\d+)', x)
            if m and int(m[1]) in STEP and int(m[2]) < 5 and int(m[3]) < len(WHY):
                x += '   <<< %s: %s%s' % (STEP[int(m[1])], RESULT[int(m[2])], ', ' + WHY[int(m[3])] if m[3] != '0' else '')
            print('  ', x)
        if seen and 'first register access' in seen[-1]:
            print('   <<< last line: the picture part never answered its first access')
    if 'CAMERA-FULL-END' in text:
        print('the test picture is in the log: camera\\tools\\full2png.py makes a picture of it')


def usb(port, full):
    import serial
    s = serial.Serial(port, 115200, timeout=0.3)
    s.dtr = True
    got = bytearray()

    def ask(cmd, quiet, limit, last=None):
        s.write(cmd.encode() + b'\r')
        begin = heard = time.time()
        at = len(got)
        while time.time() - begin < limit and time.time() - heard < quiet:
            d = s.read(65536)
            if d:
                got.extend(d)
                heard = time.time()
                if last and last in got[at:]:
                    break
    try:
        ask('camera', 2, 6)
        ask('dmesg', 3, 60)
        ask('lastlog 64', 3, 20, b'end of previous boot')
        if full:
            ask('camera full', 5, 60, b'CAMERA-FULL-END')
    finally:
        s.close()
    os.makedirs(OUT, exist_ok=True)
    p = os.path.join(OUT, 'phone-camera-%s.txt' % time.strftime('%m%d-%H%M%S'))
    with open(p, 'xb') as f:
        f.write(got)
    print('log:', p, len(got), 'bytes')
    explain(got.decode('latin-1'))


a = sys.argv[1:]
if __name__ == '__main__':
    if len(a) == 2 and a[0] == 'card':
        card(a[1])
    elif a and a[0] == 'usb' and len(a) in (2, 3) and a[2:] in ([], ['full']):
        usb(a[1], len(a) == 3)
    elif len(a) == 2 and a[0] == 'log':
        with open(a[1], 'rb') as f:
            explain(f.read().decode('latin-1'))
    else:
        sys.exit(__doc__)