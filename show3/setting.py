"""setting.py [write [my-lock] | undo [my-lock]]   key 7 of kern.leohd2 on = "fps async 2" when its memory is reserved, else 1 as before.
Goes on a tree that has show3\\apply.py. Reading the key stays 0 or 1. The serial command "fps async 0|1|2" does not go through it."""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apply  # noqa: E402

SWITCH = apply.A + r'\IOS6LeoGLSwitch.cpp'
EDITS = [
    (apply.SHOW, '/* bit 0 it can be switched, bit 1 it is on. Only looks, takes no lock */\n',
     '''/* the settings page only knows off and on: on = the three outputs, or one staging buffer where they are not there */
extern "C" int ios6leo_async_setting(int on)
{
    if(on&&!ios6leo_async_present(2))return 0;
    return ios6leo_async_present(on!=0);
}
/* bit 0 it can be switched, bit 1 it is on. Only looks, takes no lock */
'''),
    (SWITCH, 'int ios6leo_async_present(int on);', 'int ios6leo_async_setting(int on);'),
    (SWITCH, '  return ios6leo_async_present((int)value)?-1:0;\n', '  return ios6leo_async_setting((int)value)?-1:0;\n'),
]


def build(undo=False):
    apply.EDITS, was = EDITS, apply.EDITS
    try:
        return apply.build(undo)
    finally:
        apply.EDITS = was


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    with open(apply.SHOW, 'rb') as i:
        there = b'ios6leo_async_setting' in i.read()
    if there != (mode == 'undo'):
        sys.exit('NOTHING WRITTEN: it is %s in the tree' % ('already' if there else 'not'))
    text = build(mode == 'undo')
    print('%d files, all %d places found' % (len(text), len(EDITS)))
    if mode == 'check':
        return
    if os.path.exists(apply.W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    for f, t in text.items():
        with open(f, 'wb') as o:
            o.write(t)
    print({'write': 'WRITTEN', 'undo': 'UNDONE'}[mode])


if __name__ == '__main__':
    main()
