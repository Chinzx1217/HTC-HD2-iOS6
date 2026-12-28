"""rehearse_music.py   card_applemusic.py on a copy of release-pack\\ref + 320 MB storage, with made-up songs, words and settings of our player in the storage:
plan, write, again, undo byte for byte; write, a change as the phone would make it, --back, again, and once more forward. Every file of the program,
the songs and the settings compared with before. The copy (2.1 GB on C:) is deleted at the end"""
import ctypes
import hashlib
import json
import os
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
D = r'D:/scratch\emu-apps\card'
I, into, STEP = D + r'\ios6', W + r'\cell\calls\card\into_storage.py', W + r'\music\ios6\card_applemusic.py'
T, DATA, HELP = I + r'\ROOTFS.HFS', I + r'\HD2DATA.BIN', D + r'\helper_step.py'
good = True
CODE = '''import hashlib, json, os, sys
sys.dont_write_bytecode = True
W = %r
sys.path[:0] = [W + r'\\cell\\calls\\ios', W + r'\\music']
import steps as s
M, L = '/private/var/mobile/Media/', '/private/var/mobile/Library/Preferences/'
APP = '/Applications/Music~iphone.app'
def tree(c, d):
    for r in c.v.listdir(d):
        if r['type'] == 1:
            yield from tree(c, d + '/' + r['name'])
        else:
            yield d + '/' + r['name']
def plan(c, args):
    if '--made' in args:
        if not c.look(M + 'Music'):
            c.folder(M + 'Music', 501, 501, 0o755)
        for x in ('a2-0.mp3', 'a2-0.lrc', 'a2-1.mp3'):
            if not c.look(M + 'Music/' + x):
                c.file(M + 'Music/' + x, open(W + r'\\landscape\\out\\songs' + '\\\\' + x, 'rb').read(), 501, 501, 0o644)
        c.put(APP + '/Music~iphone', open(W + r'\\landscape\\out\\Music~iphone', 'rb').read())
        c.file(L + 'org.htcleo.rehearsal-playlists.plist', b'made-up playlists', 501, 501, 0o600)
        return 'made-up songs, our player 8314ED57'
    if '--touch' in args:
        c.file(L + 'org.htcleo.rehearsal.plist', b'the phone wrote this', 501, 501, 0o600)
        return 'one change'
    names = [*tree(c, APP), *tree(c, M + 'Music'), *[n for n in tree(c, L.rstrip('/')) if 'org.htcleo' in n], s.DAEMON]
    json.dump({p: hashlib.sha256(c.v.read_file(p)).hexdigest() for p in names}, open(os.environ['HASHES'], 'w'))
    return None
s.run('', plan, ('--touch', '--made'))
''' % W


def py(*a, need='', bad=False, **env):
    global good
    r = subprocess.run([sys.executable, '-B', *a], capture_output=True, text=True, encoding='utf-8', errors='replace', env={**os.environ, 'PYTHONUTF8': '1', **env})
    t = (r.stdout + r.stderr).strip()
    ok = (r.returncode != 0) == bad and need in t
    good &= ok
    print('OK   ' if ok else 'WRONG', os.path.basename(a[0]), *[os.path.basename(x) for x in a[1:]], '|', t[-420 if ok else -1500:].replace('\n', ' / '), flush=True)


def sha(p):
    with open(p, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def true(text, ok, more=''):
    global good
    good &= bool(ok)
    print('OK   ' if ok else 'WRONG', text, more, flush=True)


def hashes(name):
    py(into, 'run', HELP, T, need='already', HASHES=D + '\\' + name)
    with open(D + '\\' + name) as f:
        return json.load(f)


MARK = '/private/var/mobile/Library/Preferences/.org.htcleo.music-off'
W_OK, APPLE = 'WRITTEN AND READ BACK OK', '/Applications/Music~iphone.app/Music~iphone'
os.makedirs(I)
try:
    with open(HELP, 'w', encoding='utf-8') as f:
        f.write(CODE)
    shutil.copyfile(W + r'\release-pack\ref\ROOTFS.HFS', T)
    root = sha(T)
    py(W + r'\cydia\tools\persist.py', 'create', I, '--mb', '320', '--write')
    py(into, 'run', HELP, T, '--made', '--write', need=W_OK, HD2_UNDO=D + r'\made.undo')
    was, data = hashes('was.json'), sha(DATA)
    py(into, 'run', STEP, T, need='PLAN OK')
    true('plan wrote nothing', sha(DATA) == data)
    py(into, 'run', STEP, T, '--write', need=W_OK, HD2_UNDO=D + r'\a.undo')
    py(into, 'run', STEP, T, need='already')
    now = hashes('now.json')
    true('only the program changed', [p for p in was if now.get(p) != was[p]] == [APPLE])
    py(W + r'\cydia\tools\persist.py', 'check', I, need=' 0 damaged')
    py(into, 'undo', D + r'\a.undo', T, '--write', need='undone')
    true('undo byte for byte', sha(DATA) == data)
    py(into, 'run', STEP, T, '--write', need=W_OK, HD2_UNDO=D + r'\b.undo')
    py(into, 'run', HELP, T, '--touch', '--write', need=W_OK, HD2_UNDO=D + r'\touch.undo')
    py(into, 'undo', D + r'\b.undo', T, '--write', bad=True)
    py(into, 'run', STEP, T, '--back', '--write', need=W_OK, HD2_UNDO=D + r'\back.undo')
    py(into, 'run', STEP, T, '--back', need='already')
    now = hashes('back.json')
    true('--back stops leo-music', now.get(MARK) == hashlib.sha256(b'1').hexdigest())
    true('after --back our player, songs, words, settings as before', all(now.get(p) == was[p] for p in was), '%d files; new: %s' % (len(was), [p for p in now if p not in was]))
    py(into, 'run', STEP, T, '--write', need=W_OK, HD2_UNDO=D + r'\again.undo')
    py(into, 'run', STEP, T, need='already')
    true('forward starts it again', hashes('again.json').get(MARK) == hashlib.sha256(b'0').hexdigest())
    py(W + r'\cydia\tools\persist.py', 'check', I, need=' 0 damaged')
    true('ROOTFS.HFS as before', sha(T) == root)
finally:
    shutil.rmtree(D)
print('ALL AS IT MUST' if good else 'NOT ALL RIGHT')
sys.exit(0 if good else 1)
