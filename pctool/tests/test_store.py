"""test_store.py      songs, with and without the storage, on a copy of ROOTFS.HFS in a temporary folder (made here, deleted at the end with "clean").
Every state on the storage is read back with persist.py's own View as well, and the volume is compared file by file."""
import ctypes
import hashlib
import os
import random
import shutil
import subprocess
import sys
import time

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
T = r'D:/scratch\emu-pctool'
os.environ['HD2_UNDO_DIR'] = T + r'\undo'
sys.path.insert(0, W + r'\pctool\src')
import card  # noqa: E402
import hfs  # noqa: E402
import hfs_edit  # noqa: E402
import songs  # noqa: E402
import store  # noqa: E402

IMAGE, DATA, PC = T + r'\ROOTFS.HFS', T + r'\HD2DATA.BIN', T + r'\pc'


def say(name, ok, text=''):
    print('%-5s %s %s' % ('OK' if ok else 'WRONG', name, text), flush=True)
    if not ok:
        sys.exit(1)


def digest(path):
    with open(path, 'rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def persist(*words):
    r = subprocess.run([sys.executable, '-B', W + r'\cydia\tools\persist.py', words[0], T] + list(words[1:]), capture_output=True, text=True)
    return r.returncode, (r.stdout + r.stderr).strip()


def whole(k):
    """{path: digest} of the whole system"""
    with k.reading() as (_f, v):
        out, names = {}, {r['cnid']: (p, n) for (p, n), r in v.records().items()}
        for (p, n), r in v.records().items():
            path, at = [n], p
            while at in names and at != 2:
                path.append(names[at][1])
                at = names[at][0]
            path = '/'.join(path[::-1])                     # the record holds dates, size and places; contents only where the songs are
            out[path] = r['raw'], hashlib.md5(v.data_fork(r).read()).digest() if r['type'] == 2 and 'Media/' in path else 0
        return out, v.free_blocks


def song(name, size, seed=0):
    p = PC + '\\' + name
    with open(p, 'wb') as f:
        f.write(random.Random(name + str(seed)).randbytes(size))
    return p


def run(k, mode):
    before, free = whole(k)
    names = songs.look(k)
    say(mode + ' empty list', names[0] == [], 'room %d MB' % (names[1] >> 20))
    a = [song('Lied %d.mp3' % i, 3000000 + i * 777777) for i in range(6)] + [song('\u5b57\u5e55 \u30ac.m4a', 4096), song('empty.mp3', 0)]
    with open(PC + '\\Lied 1.lrc', 'w', encoding='utf-8') as f:
        f.write('[00:01.00]one')
    todo = songs.gather(a)[0]
    say(mode + ' words come along', len(todo) == 9)
    t = time.time()
    marks = []
    new, left = songs.add(k, todo, lambda i, n: marks.append(i / n))
    say(mode + ' add', len(new) == 8 and left == [('empty.mp3', 'empty')], '%.1f s %d steps %s' % (time.time() - t, len(marks), left))
    say(mode + ' progress grows', marks == sorted(marks) and marks[-1] == 1)
    listed = songs.look(k)
    say(mode + ' list', len(listed[0]) == 7 and [w for _n, _s, w in listed[0]].count(True) == 1)
    after, free2 = whole(k)
    say(mode + ' nothing else changed', {p: d for p, d in after.items() if 'Media/Music' not in p and not p.endswith('/Media')} == {p: d for p, d in before.items() if 'Media/Music' not in p and not p.endswith('/Media')})
    with k.reading() as (_f, v):
        for p in a[:-1]:
            with open(p, 'rb') as f:
                say(mode + ' content', v.read_file(songs.FOLDER + '/' + hfs_edit.hfs_name(os.path.basename(p))) == f.read())
    say(mode + ' again', [w for _n, w in songs.add(k, todo)[1]] == ['there'] * 7 + ['empty'])
    song('Lied 0.mp3', 5000, 1)
    say(mode + ' same name', songs.add(k, [PC + '\\Lied 0.mp3'])[1] == [('Lied 0.mp3', 'same')])
    with open(PC + '\\Lied 1.lrc', 'w', encoding='utf-8') as f:
        f.write('[00:02.00]two')
    songs.add(k, [PC + '\\Lied 1.lrc'])
    with k.reading() as (_f, v):
        say(mode + ' new words', v.read_file(songs.FOLDER + '/Lied 1.lrc') == b'[00:02.00]two')
    k.undo(k.last())
    with k.reading() as (_f, v):
        say(mode + ' old words again', v.read_file(songs.FOLDER + '/Lied 1.lrc') == b'[00:01.00]one')
    songs.delete(k, ['Lied 1.mp3', 'Lied 2.mp3'])
    say(mode + ' delete', len(songs.look(k)[0]) == 5 and whole(k)[1] > free2)
    k.undo(k.last())
    say(mode + ' undo', whole(k) == (after, free2))
    os.makedirs(PC + r'\back', exist_ok=True)
    out = songs.copy_out(k, ['Lied 1.mp3'], PC + r'\back')
    say(mode + ' copy out', out and digest(PC + '\\back\\' + out[0]) == digest(a[1]) and os.path.exists(PC + '\\back\\' + os.path.splitext(out[0])[0] + '.lrc'))
    try:
        songs.delete(k, ['nothing.mp3'])
    except card.Problem as e:
        say(mode + ' unknown name', e.word == 'changed')
    songs.delete(k, [n for n, _s, _w in songs.look(k)[0]])
    say(mode + ' all deleted', songs.look(k)[0] == [] and whole(k)[1] == free)


def storage_only(k):
    base = digest(IMAGE)
    run(k, 'storage')
    code, text = persist('check')
    say('persist.py check', code == 0, text.splitlines()[-2])
    # many batches, one undo
    before = whole(k)
    many = [song('Big %d.wav' % i, 23000000) for i in range(7)]
    with open(DATA, 'rb') as d, open(IMAGE, 'rb') as b:
        g = store.View(b, d).s['generation']
    new, left = songs.add(k, many)
    with open(DATA, 'rb') as d, open(IMAGE, 'rb') as b:
        g2 = store.View(b, d).s['generation']
    say('several states', len(new) == 7 and g2 - g > 2, '%d' % (g2 - g))
    k.undo(k.last())
    say('one undo for all of them', whole(k) == before)
    code, text = persist('check')
    say('persist.py check', code == 0, text.splitlines()[-2])
    # cut off at every write
    raw = {}

    class Cut:
        def __init__(self, f, n):
            self.f, self.n = f, n

        def seek(self, p):
            self.p = p
            self.f.seek(p)

        def read(self, n):
            return self.f.read(n)

        def write(self, data):
            self.f.seek(self.p)
            raw.setdefault(self.p, self.f.read(len(data)))
            self.f.seek(self.p)
            if self.n == 0:
                self.f.write(data[:len(data) // 2 // 512 * 512])
                raise OSError('cable')
            self.n -= 1
            self.f.write(data)

        def flush(self):
            self.f.flush()

        def fileno(self):
            return self.f.fileno()

        def close(self):
            self.f.close()
    plain = card.Card.open_data
    small, n, ends = [song('Cut %d.mp3' % i, 900000) for i in range(2)], 0, []
    while True:
        k.open_data = lambda w=False, n=n: Cut(plain(k, True), n) if w else plain(k)
        raw.clear()
        try:
            songs.add(k, small)
            done = True
        except OSError:
            done = False
        k.open_data = lambda w=False: plain(k, w)
        now = whole(k)
        ends.append((done, now == before, len(songs.look(k)[0])))
        if now != before and not done:
            k.undo(k.last())                    # the last page was written although the cable was gone
            say('undo after a cut', whole(k) == before)
        if done:
            break
        n += 1
        if n > 40:
            break
    say('cut at every write', all(d or same or c == 2 for d, same, c in ends) and ends[-1][0], '%d cuts' % n)
    # the phone wrote since: no undo
    name = k.last()
    with open(DATA, 'r+b') as d, open(IMAGE, 'rb') as b:
        v = store.View(b, d)
        v.seek(v.size - 5000)
        v.write(b'x')
        v.commit()
    try:
        k.undo(name)
        say('undo after the phone', False)
    except card.Problem as e:
        say('undo after the phone is refused', e.word == 'undo_other')
    try:
        while True:
            left = songs.add(k, [song('Fill %d.wav' % random.randrange(10**9), 60000000)])[1]
            if left:
                break
    except card.Problem as e:
        left = [('', e.word)]
    say('full', left[0][1] in ('room', 'full'), str(left))
    with open(DATA, 'rb') as d, open(IMAGE, 'rb') as b:
        say('places left for the phone', store.View(b, d).places() >= 0, '%d' % store.View(b, d).places())
    code, text = persist('check')
    say('persist.py check', code == 0, text.splitlines()[-2])
    say('ROOTFS.HFS untouched', digest(IMAGE) == base)


if __name__ == '__main__':
    if sys.argv[1:] == ['clean']:
        assert os.path.basename(T) == 'emu-pctool'
        shutil.rmtree(T)
        sys.exit()
    os.makedirs(PC, exist_ok=True)
    if not os.path.exists(IMAGE):
        shutil.copyfile(W + r'\release-pack\card\ios6\ROOTFS.HFS', IMAGE)
    if os.path.exists(DATA):
        os.remove(DATA)
    if 'plain' not in sys.argv:
        code, text = persist('create', '--mb', '384', '--write')
        say('storage made', code == 0, text[-300:])
        storage_only(card.Card(IMAGE))
        os.remove(DATA)
    run(card.Card(IMAGE), 'plain')
    print('ALL OK')
