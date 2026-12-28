"""test_exe_ipa.py LETTER EXE IPA OUT   the finished exe on a desktop of its own that is never shown: the .ipa is dropped on it, it asks, it installs.
LETTER = drive letter made with subst whose folder ios6 holds a test COPY of ROOTFS.HFS and HD2DATA.BIN; OUT = new folder."""
import ctypes
import os
import subprocess
import sys
import time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), r'songs\public\exe-src'))
import test_window as old  # noqa: E402
sys.path[0] = os.path.dirname(HERE) + r'\src'
for m in ('app', 'card', 'hfs', 'hfs_edit'):
    sys.modules.pop(m, None)
U = ctypes.windll.user32


def inside():
    letter, exe, ipa, out = sys.argv[2:6]
    os.environ.update(HD2_DRIVES=letter, HD2_UNDO_DIR=out + '\\undo')
    log = open(out + '\\window.txt', 'w', encoding='utf-8', buffering=1)
    bad = [0]

    def say(name, ok, more=''):
        bad[0] += not ok
        print('ok    ' if ok else 'FAILED', name, more, file=log)
    try:
        import apps
        import card
        k, want = card.Card(letter + ':\\ios6\\ROOTFS.HFS'), apps.Ipa(ipa)
        say('not there before', want.ident not in [a[0] for a in apps.look(k)[0]])
        p = subprocess.Popen([exe, ipa], cwd=out)
        begun, main, box = time.time(), None, None
        while time.time() - begun < 300 and not box:
            time.sleep(0.5)
            both = old.windows(old.children(p.pid) | {p.pid})
            main = next((h for h, c in both if c == 'TkTopLevel'), main)
            box = next((h for h, c in both if c == '#32770'), None)
        say('the exe starts, finds the card and asks', bool(main and box), 'after %.1f s' % (time.time() - begun))
        if bad[0]:                                                       # a box without the window: another copy is open; nothing more to test
            subprocess.run(['taskkill', '/T', '/F', '/PID', str(p.pid)], capture_output=True)
            raise SystemExit('stopped here')
        U.PostMessageW(ctypes.c_void_p(box or 0), 0x111, 6, 0)          # Yes
        begun, there = time.time(), []
        while time.time() - begun < 300 and not there:
            time.sleep(2)
            try:
                with k.reading() as (_f, v):
                    there = [a for a in apps.found(v) if a[0] == want.ident]
                    same = there and v.read_file(there[0][3] + '/' + want.program) == want.files[want.program][0]
            except Exception:
                there = []
        say('installed in a folder of its own, program byte for byte', bool(there) and there[0][4].startswith(apps.MINE + '/') and same, '%.0f s' % (time.time() - begun))
        time.sleep(8)
        both = old.windows(old.children(p.pid) | {p.pid})
        for n, (h, c) in enumerate(x for x in both if x[1] in ('TkTopLevel', '#32770')):
            old.picture(h, out + '\\exe-%d-%s.png' % (n, c.strip('#')))
        for h, c in both:
            if c == '#32770':
                U.PostMessageW(ctypes.c_void_p(h), 0x111, 2, 0)          # the message at the end
        time.sleep(2)
        U.PostMessageW(ctypes.c_void_p(main), 0x10, 0, 0)
        say('the exe closes', p.wait(60) == 0)
        apps.remove(k, [want.ident])
        say('removed again', want.ident not in [a[0] for a in apps.look(k)[0]])
        print('ALL OK' if not bad[0] else '%d FAILED' % bad[0], file=log)
    except BaseException:
        import traceback
        traceback.print_exc(file=log)
        print('STOPPED', file=log)
    os._exit(0)


if __name__ == '__main__':
    if sys.argv[1] == '--inside':
        inside()
    os.makedirs(sys.argv[4])
    old.__file__ = os.path.abspath(__file__)
    old.hidden()
