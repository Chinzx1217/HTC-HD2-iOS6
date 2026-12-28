"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   the compass gives as many values as iOS asks for. Without a word: check only.
Changes only IOS6LeoCompass.h. No boot word. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.

iOS asks the magnetometer for a value every 25 ms, the driver gave one every 50 ms (and 1 to 2 ms more each time). All filters of iOS
count values, not time: at half the rate everything it shows comes twice as late. One measurement of the chip takes 12.6 ms, so 25 ms is
no problem. Still no measurement at all while no app wants the heading, while the screen is dark or a finger is down."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COM = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoCompass.h'
EDITS = [
    ('enum {LEO_MAG_MIN_US=50000,', '''/* iOS asks for 25000 us and its filters count samples, not time: at half the rate the
 * heading comes twice as late. One measurement of the chip takes 12.6 ms. */
enum {LEO_MAG_MIN_US=25000,'''),
    ('  sampleDue=programStart+(uint64_t)period(now)*1000ULL;\n', '''  /* From the time this one was due, not from when it began: the timer counts whole
   * milliseconds, and each one lost would make the rate lower. Far behind = start again. */
  uint64_t length=(uint64_t)period(now)*1000ULL,due=sampleDue+length;
  sampleDue=due>programStart&&due<=programStart+length?due:programStart+length;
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