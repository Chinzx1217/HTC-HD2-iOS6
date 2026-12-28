"""rehearse_sim.py [page|page4|page5]   card_sim.py on a copy of release-pack\\ref + 320 MB storage in a temporary folder, through into_storage.py, as on the card.
The copy first gets the state of the phone since 28 Dec 10:57: leo-cell A84BB297, the daemon 9371CB0B, then card_page2.py (page A819B5B9).
Then: plan, write, again, byte undo, write, one change of the phone in between, byte undo (must be refused), --old, again, storage check.
page: then also card_page3.py (page of cydia\\apn-next) on top, and its way back.
page4: only card_page4.py (page of cydia\\apn-next3), over A819B5B9 and over the page of apn-next, with its way back from both. page5: the same with card_page5.py (page of cydia\\apn-next4), over A819B5B9 and over the page of apn-next3.
The two programs and the five files of the page are compared each time. The copy is deleted at the end. Run it through turn.py."""
import ctypes
import hashlib
import json
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(os.path.dirname(S)))
D = r'D:/scratch\emu-sim\card'
I, T, H = D + r'\ios6', D + r'\ios6\ROOTFS.HFS', D + r'\helper_step.py'
INTO, PERSIST, STEP = W + r'\cell\calls\card\into_storage.py', W + r'\cydia\tools\persist.py', S + r'\card_sim.py'
BUNDLE, CELL, DAEMON = '/System/Library/PreferenceBundles/HD2Settings.bundle/', '/usr/sbin/leo-cell', '/usr/local/libexec/leo-wifi-dhcp'
OLDPAGE = W + r'\cydia\apn-carriers\out\panel\HD2Settings.bundle'


def table(page, cell, daemon):
    with open(page + r'\TESTED.json') as f:
        r = {BUNDLE + n.replace('\\', '/'): h for n, h in json.load(f).items()}
    return {**r, CELL: cell, DAEMON: daemon}


with open(S + r'\TESTED.json') as f:
    tested = json.load(f)
A84 = tested['was']['leo-cell'][0]
WIFI = next(x for x in tested['was']['leo-wifi-dhcp'] if x.startswith('9371cb0b'))
PHONE = table(W + r'\cydia\apn-sim', A84, WIFI)
NEW = table(W + r'\cydia\apn-sim', tested['new']['leo-cell'], tested['new']['leo-wifi-dhcp'])
assert len(NEW) == 7
FIRST = {BUNDLE + n.replace(BUNDLE, ''): OLDPAGE + '\\' + n.replace(BUNDLE, '').replace('/', '\\') for n in PHONE if n.startswith(BUNDLE)}
FIRST[CELL] = W + r'\cell\ios\out\leo-cell'
FIRST[DAEMON] = W + r'\wifi-1228\out\daemon\leo-wifi-dhcp'       # directly, not with card_wifi.py: that also wants the Wi-Fi page of the morning
for n, h in ((CELL, A84), (DAEMON, WIFI)):
    with open(FIRST[n], 'rb') as f:
        assert hashlib.sha256(f.read()).hexdigest() == h, n
HELP = '''import hashlib, json, os, sys
sys.dont_write_bytecode = True
sys.path.insert(0, %r)
import steps as s
assert s.DAEMON == %r
def plan(c, args):
    if '--touch' in args:
        c.file('/private/var/mobile/Library/Preferences/org.htcleo.rehearsal.plist', b'the phone wrote this', 501, 501, 0o600)
        return 'one change'
    if '--phone' in args:
        for path, here in %r.items():
            with open(here, 'rb') as f:
                b = f.read()
            if c.look(path):
                c.put(path, b)
            else:                                            # leo-cell came onto the phone later than release-pack\\\\ref
                c.file(path, b, 0, 0, 0o755)
        return 'page and leo-cell of the phone'
    with open(os.environ['HASHES'], 'w') as f:
        json.dump({p: hashlib.sha256(c.v.read_file(p)).hexdigest() for p in %r}, f)
    return None
s.run('', plan, ('--touch', '--phone'))
''' % (W + r'\cell\calls\ios', DAEMON, FIRST, list(NEW))
good = True


def py(*a, need='', bad=False, **env):
    global good
    r = subprocess.run([sys.executable, '-B', *a], capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONUTF8': '1', **env})
    t = (r.stdout + r.stderr).strip()
    ok = (r.returncode != 0) == bad and need in t
    good &= ok
    print('OK   ' if ok else 'WRONG', os.path.basename(a[0]), *[os.path.basename(x) for x in a[1:]], '|', t[-300 if ok else -1500:].replace('\n', ' / '), flush=True)
    if not ok:
        raise SystemExit('stopped at the first thing that is not as it must')


def files_are(want, word):
    py(INTO, 'run', H, T, need='already', HASHES=D + r'\now.json')
    with open(D + r'\now.json') as f:
        now = json.load(f)
    wrong = [p + ' ' + now[p][:8] for p in want if now[p] != want[p]]
    print('WRONG ' + ', '.join(wrong) if wrong else 'OK    all seven files are ' + word, flush=True)
    if wrong:
        raise SystemExit(1)


def only_page(number):                                       # card_page4.py over the pages of card_page2 and 3; card_page5.py over those of 2 and 4
    first, step = [W + r'\cydia\apn-carriers\card_page%d.py' % n for n in (number - 1, number)]
    pages = {3: 'apn-next', 4: 'apn-next3', 5: 'apn-next4'}
    before, last = [table(W + '\\cydia\\' + pages[n], A84, WIFI) for n in (number - 1, number)]
    for n, was, word in ((1, PHONE, 'page A819B5B9'), (2, before, 'page of ' + pages[number - 1])):
        if n == 2:
            py(INTO, 'run', first, T, '--write', need='READ BACK OK', HD2_UNDO=D + r'\n3')
        files_are(was, word)
        py(INTO, 'run', step, T, '--write', need='READ BACK OK', HD2_UNDO=D + r'\n4%d' % n)
        files_are(last, 'the last page, programs untouched')
        py(INTO, 'run', step, T, need='already installed')
        py(INTO, 'run', first, T, need='STOP', bad=True)
        py(INTO, 'run', step, T, '--old', '--write', need='READ BACK OK', HD2_OLD=D + r'\n4%d.old' % n, HD2_UNDO=D + r'\n5%d' % n)
        files_are(was, word + ' again')


os.makedirs(I)
try:
    with open(H, 'w', encoding='utf-8') as f:
        f.write(HELP)
    shutil.copyfile(W + r'\release-pack\ref\ROOTFS.HFS', T)
    py(PERSIST, 'create', I, '--mb', '320', '--write')
    py(INTO, 'run', H, T, '--phone', '--write', need='READ BACK OK', HD2_UNDO=D + r'\u0')
    py(INTO, 'run', W + r'\cydia\apn-carriers\card_page2.py', T, '--write', need='READ BACK OK', HD2_UNDO=D + r'\up')
    files_are(PHONE, 'those of the phone')
    if sys.argv[1:] in (['page4'], ['page5']):
        only_page(int(sys.argv[1][-1]))
    else:
        py(INTO, 'run', STEP, T, need='PLAN OK')
        files_are(PHONE, 'still those of the phone')
        py(INTO, 'run', STEP, T, '--write', need='READ BACK OK', HD2_UNDO=D + r'\u1')
        files_are(NEW, 'the new ones')
        py(INTO, 'run', STEP, T, need='already installed')
        py(INTO, 'undo', D + r'\u1', T, '--write')
        files_are(PHONE, 'those of the phone after the byte undo')
        py(INTO, 'run', STEP, T, '--write', need='READ BACK OK', HD2_UNDO=D + r'\u2')
        files_are(NEW, 'the new ones')
        py(INTO, 'run', H, T, '--touch', '--write', need='READ BACK OK', HD2_UNDO=D + r'\u3')
        py(INTO, 'undo', D + r'\u2', T, '--write', need='written since', bad=True)
        files_are(NEW, 'still the new ones')
        py(INTO, 'run', STEP, T, '--old', '--write', need='READ BACK OK', HD2_OLD=D + r'\u2.old', HD2_UNDO=D + r'\u4')
        files_are(PHONE, 'those of the phone again')
        py(INTO, 'run', STEP, T, '--old', need='already installed', HD2_OLD=D + r'\u2.old')
        if sys.argv[1:] == ['page']:
            page3 = W + r'\cydia\apn-carriers\card_page3.py'
            both = table(W + r'\cydia\apn-next', tested['new']['leo-cell'], tested['new']['leo-wifi-dhcp'])
            py(INTO, 'run', STEP, T, '--write', need='READ BACK OK', HD2_UNDO=D + r'\u5')
            py(INTO, 'run', page3, T, '--write', need='READ BACK OK', HD2_UNDO=D + r'\u6')
            files_are(both, 'the new programs and the next page')
            py(INTO, 'run', page3, T, need='already installed')
            py(INTO, 'run', STEP, T, need='already installed')
            py(INTO, 'run', page3, T, '--old', '--write', need='READ BACK OK', HD2_UNDO=D + r'\u7')
            files_are(NEW, 'the new programs and the page of before')
    py(PERSIST, 'check', I, need=' 0 damaged')
finally:
    shutil.rmtree(D)
print('ALL AS IT MUST')
