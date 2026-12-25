"""test_card.py [IMAGE]   card_wifiloc.py on a copy-on-write overlay in memory; IMAGE (default: W\\qemu\\sd\\virtual-sd.img) is opened read-only, never written. Idle."""
import contextlib
import ctypes
import io
import os
import runpy
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
A = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(os.path.dirname(A))
sys.path[:0] = [W + r'\music', W + r'\wifi-panel\tools', W + r'\bt-rootfs\tools', W + r'\tools', W + r'\hd2-settings\next\tools']
import hfs_add  # noqa: E402
import overlay_card as oc  # noqa: E402
import rootfs_patch as rp  # noqa: E402
import undo  # noqa: E402

IMAGE = sys.argv[1] if len(sys.argv) > 1 else W + r'\qemu\sd\virtual-sd.img'
JOURNAL, TOOL, COMPASS = A + r'\out\undo-test.bin', A + r'\tools\card_wifiloc.py', W + r'\compass\card_compass.py'
LIB, JOB = '/usr/lib/leo-wifiloc.dylib', '/System/Library/LaunchDaemons/com.apple.locationd.plist'
real_fsync = os.fsync
os.fsync = lambda fd: None if fd == -1 else real_fsync(fd)
base, size = rp.open_target(IMAGE, None if IMAGE.upper().endswith('.HFS') else 'ios6/ROOTFS.HFS', False)
bad = 0


class Card(oc.Card):
    def __init__(self):
        self.f, self.d, self.size, self.saved, self.left = base, {}, size, {}, None


def run(card, script, *args):
    if os.path.exists(JOURNAL):
        os.remove(JOURNAL)
    rp.open_target = lambda t, i, w: ((undo.Journaled(oc.View(card, True), JOURNAL) if w else oc.View(card, False)), size)
    rp.qemu_running = lambda: False
    keep, sys.argv, out, code = sys.argv, [script, 'overlay.img', *args], io.StringIO(), None
    try:
        with contextlib.redirect_stdout(out):
            runpy.run_path(script, run_name='__main__')
    except SystemExit as e:
        code = e.code
    finally:
        sys.argv = keep
    return code, out.getvalue()


def ok(what, yes, more=''):
    global bad
    print('ok   ' if yes else 'WRONG', what, more)
    bad += not yes


def look(card, path):
    c = hfs_add.Changes(oc.View(card, False))
    return c.v.read_file(path) if c.look(path) else None


card = Card()
code, text = run(card, TOOL)
print('     as the image is:', code or text.strip())
if 'not switched on' in str(code):
    ok('refused while locationd is off', not card.d)
    code, text = run(card, COMPASS, '--write')
    ok('card_compass.py first', code is None and 'READ BACK OK' in text, code or '')
before, job, lib = dict(card.d), look(card, JOB), look(card, LIB)
code, text = run(card, TOOL)
ok('dry run writes nothing', code is None and 'PLAN OK' in text and card.d == before, code or text.strip())
code, text = run(card, TOOL, '--write')
ok('write', code is None and 'READ BACK OK' in text, code or '')
ok('library is there, start file as before', look(card, LIB) == open(A + r'\out\leo-wifiloc.dylib', 'rb').read() and look(card, JOB) == job)
v = oc.View(card, True)
for at, _new, was in reversed(undo.records(JOURNAL)):
    v.seek(at)
    v.write(was)
ok('undo', look(card, LIB) == lib and look(card, JOB) == job)
code, _text = run(card, TOOL, '--write')
done = dict(card.d)
code, text = run(card, TOOL, '--write')
ok('again writes nothing', code is None and 'nothing written' in text and card.d == done, code or '')
if os.path.exists(JOURNAL):
    os.remove(JOURNAL)
print('FAILED' if bad else 'ALL OK')
sys.exit(bad != 0)
