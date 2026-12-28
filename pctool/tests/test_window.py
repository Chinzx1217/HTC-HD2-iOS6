"""test_window.py LETTER EXE PICTURES OUT    the window, then the finished exe, on a desktop of their own that is never shown on the screen.
LETTER = drive letter made with subst whose folder ios6 holds a test COPY of ROOTFS.HFS and HD2DATA.BIN; PICTURES = folder with test pictures;
OUT = new folder for the results. Nothing is clicked with the mouse, no window of the user is touched."""
import ctypes
import os
import sys
import threading
import time

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, W + r'\songs\public\exe-src')
import test_window as old  # noqa: E402    its hidden desktop, pictures of windows, list of windows
sys.path.pop(0)
for m in ('app', 'card', 'hfs', 'hfs_edit'):
    sys.modules.pop(m, None)
sys.path[:0] = [os.path.dirname(HERE) + r'\src', HERE]
U = ctypes.windll.user32


def inside():
    letter, exe, pics, out = sys.argv[2:6]
    os.environ.update(HD2_DRIVES=letter, HD2_UNDO_DIR=out + '\\undo')
    log = open(out + '\\window.txt', 'w', encoding='utf-8', buffering=1)
    bad = [0]

    def say(name, ok, more=''):
        bad[0] += not ok
        print('ok    ' if ok else 'FAILED', name, more, file=log)
    try:
        import app
        import apps
        import card
        import photos
        import songs
        import subprocess
        import test_apps
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
        real, card.find = card.find, lambda: None
        a = app.App()
        told, asked = [], []
        a.tell = lambda text, bad=False: told.append(text)
        a.ask = lambda text: asked.append(text) or True

        def run(until, seconds=400):
            end, longest, last = time.time() + seconds, 0, time.time()
            while not until() and time.time() < end:
                a.root.update()
                longest, last = max(longest, time.time() - last), time.time()
                time.sleep(0.01)
            a.root.update()
            return until(), longest

        def shot(name):
            a.root.update()
            old.picture(U.GetParent(ctypes.c_void_p(a.root.winfo_id())), out + '\\' + name + '.png')
        a.lang = 1
        run(lambda: False, 1)
        a.draw()
        shot('steps')
        say('no card: steps shown, only Refresh can be pressed', a.shown[0] == 'steps' and [n for n, b in a.buttons.items() if not b.instate(['disabled'])] == ['refresh'])
        card.find = real
        good, slow = run(lambda: a.state == 'ready' and not a.busy)
        say('card found by itself', good, a.state)
        k = a.card
        say('it is a card with the storage', k.storage)
        first = {p: list(a.lists[p]) for p in app.PAGES}
        words = []
        for n, size in (('Test Song.mp3', 3000000), ('\u6d4b\u8bd5\u6b4c\u66f2.m4a', 200000)):
            words.append(out + '\\' + n)
            with open(words[-1], 'wb') as f:
                f.write(os.urandom(size))
        with open(out + '\\Test Song.lrc', 'w', encoding='utf-8') as f:
            f.write('[00:01.00]one')
        a.pick_files = lambda: words
        gate, add = threading.Event(), songs.add

        def held(k, files, step):
            def wait(i, n):
                step(i, n)
                gate.wait(120)                                          # stands still in the writing until the window was looked at
            return add(k, files, wait)
        songs.add = held
        a.buttons['music_add'].invoke()
        run(lambda: a.doing == 'writing' or not a.busy)
        shot('music-writing')
        a.close()
        gate.set()
        songs.add = add
        say('no closing while it writes', a.t('busy') in told)
        good, slow = run(lambda: not a.busy)
        say('songs added', good and len(a.lists['music']) == len(first['music']) + 2, 'longest stop of the window %.2f s' % slow)
        shot('music')
        a.turn('photos')
        a.pick_files = lambda: [os.path.join(pics, n) for n in sorted(os.listdir(pics))]
        a.buttons['photos_add'].invoke()
        good, slow = run(lambda: not a.busy)
        say('pictures added, the bad one is named', good and len(a.lists['photos']) == len(first['photos']) + len(os.listdir(pics)) - 1 and 'bad.jpg' in told[-1], '%.2f s' % slow)
        shot('photos')
        a.turn('apps')
        signed = test_apps.macho.ready(test_apps.program(), 'org.example.hd2test')[0]
        a.pick_files = lambda: [test_apps.ipa(signed)]
        a.buttons['apps_add'].invoke()
        good, slow = run(lambda: not a.busy)
        say('app installed', good and len(a.lists['apps']) == len(first['apps']) + 1)
        shot('apps')
        a.pick_files = lambda: [test_apps.ipa(test_apps.program(crypt=1))]
        a.buttons['apps_add'].invoke()
        run(lambda: not a.busy)
        say('encrypted app refused with its reason', told[-1] == a.t('app_crypt'))
        run(lambda: a.state == 'ready' and not a.busy)
        a.tree.selection_set(a.tree.get_children()[0])
        a.root.update()
        a.buttons['apps_delete'].invoke()
        run(lambda: not a.busy)
        say('app removed after a question', len(a.lists['apps']) == len(first['apps']) and a.t('ask_remove') in asked[-1])
        a.buttons['undo'].invoke()
        run(lambda: not a.busy)
        say('undo: it is there again', len(a.lists['apps']) == len(first['apps']) + 1)
        a.show_help()
        shot('help')
        for lang in (0, 2):
            a.speak(lang)
            shot('help-%d' % lang)
        a.show_help()
        for page in app.PAGES:
            a.turn(page)
            shot(page + '-ja')
        a.root.destroy()
        if exe == '-':                                                  # the window only
            print('ALL OK' if not bad[0] else '%d FAILED' % bad[0], file=log)
            os._exit(0)

        p = subprocess.Popen([exe, os.path.join(pics, 'd.webp')], cwd=out)

        def pids():
            return old.children(p.pid) | {p.pid}
        begun, main, box = time.time(), None, None
        while time.time() - begun < 240 and not box:
            time.sleep(0.5)
            all_ = old.windows(pids())
            main = next((h for h, c in all_ if c == 'TkTopLevel'), main)
            box = next((h for h, c in all_ if c == '#32770'), None)
        say('the exe starts, finds the card and asks about the dropped picture', bool(main and box), 'after %.1f s' % (time.time() - begun))
        U.PostMessageW(ctypes.c_void_p(box or 0), 0x111, 6, 0)          # Yes
        begun, there = time.time(), False
        while time.time() - begun < 240 and not there:
            time.sleep(2)
            try:
                there = len(photos.look(k)[0]) == len(a.lists['photos']) + 1
            except Exception:
                pass
        say('the exe has written it', there)
        time.sleep(6)
        old.picture(main, out + '\\exe.png')
        U.PostMessageW(ctypes.c_void_p(main), 0x10, 0, 0)
        say('the exe closes', p.wait(60) == 0)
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
