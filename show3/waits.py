"""waits.py [write [my-lock] | undo [my-lock]]   "Faster drawing" of the settings page sets gpu opt 20 (caches, table) and no longer 22.
Bit 2 (no wait after each drawing) lets the next drawing's texture and vertex constants be written while the one before is still being
drawn: hd2gl_pm4.inc, texture() and draw(). Serial "gpu opt 22" still sets it for comparison. Independent of setting.py, any order."""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apply  # noqa: E402

SWITCH = apply.A + r'\IOS6LeoGLSwitch.cpp'
EDITS = [(SWITCH, 'enum {SPEED=22};  ', 'enum {SPEED=20};  ')]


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
    text = build(mode == 'undo')
    print('1 file, the place is found')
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
