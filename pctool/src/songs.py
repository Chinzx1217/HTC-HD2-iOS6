"""Songs and their words (.lrc) in /private/var/mobile/Media/Music: list, add, delete, copy out."""
import os

import card
import hfs_edit
from card import Problem

KINDS = ('.mp3', '.m4a', '.aac', '.wav', '.caf', '.aif', '.aiff')
WORDS = '.lrc'
MEDIA, FOLDER = '/private/var/mobile/Media', '/private/var/mobile/Media/Music'
PLAYER = '/Applications/Music~iphone.app/Music~iphone'


def stem(name):
    return os.path.splitext(name)[0].lower()


def files_of(v):
    try:
        inside = v.listdir(FOLDER)
    except FileNotFoundError:                   # no folder before the first song
        return []
    return sorted((r for r in inside if r['type'] == 2 and not r['name'].startswith('.')), key=lambda r: card.shown(r['name']).lower())


def look(k):
    """([(name on the card, bytes, has words)], free bytes). Words without a song are in the list too"""
    with k.reading() as (f, v):
        try:
            if FOLDER.encode() + b'\0' not in v.read_file(PLAYER):
                raise Problem('unknown')
        except FileNotFoundError:
            raise Problem('unknown')
        files = files_of(v)
        words = {stem(r['name']) for r in files if r['name'].lower().endswith(WORDS)}
        songs = {stem(r['name']) for r in files if not r['name'].lower().endswith(WORDS)}
        return [(r['name'], v.data_fork(r).size, stem(r['name']) in words) for r in files
                if not (r['name'].lower().endswith(WORDS) and stem(r['name']) in songs)], k.room(f, v)


def gather(paths):
    """(songs and words, number of files of other kinds) from files and folders; the words beside a song come along"""
    songs, other = [], 0
    for p in paths:
        p = os.path.abspath(p)
        if os.path.isdir(p):
            songs += [os.path.join(t, x) for t, _d, names in os.walk(p) for x in sorted(names) if x.lower().endswith(KINDS + (WORDS,))]
        elif p.lower().endswith(KINDS + (WORDS,)):
            songs.append(p)
        else:
            other += 1
    for p in list(songs):
        w = os.path.splitext(p)[0] + WORDS
        if not p.lower().endswith(WORDS) and os.path.isfile(w):
            songs.append(w)
    seen = set()
    return [p for p in songs if not (p.lower() in seen or seen.add(p.lower()))], other


def add(k, paths, step=lambda *_: None):
    """returns (names written, [(name, why not)]) with why = there, same, room, empty, read. New words take the place of the old ones"""
    new, left, todo = [], [], []
    with k.reading() as (f, v):
        there = {r['name'].lower(): r for r in v.listdir(FOLDER)} if hfs_edit.Changes(f).look(FOLDER) else {}
        room = k.room(f, v)
        for path in paths:
            name = hfs_edit.hfs_name(os.path.basename(path))
            low, words = name.lower(), path.lower().endswith(WORDS)
            try:
                size = os.path.getsize(path)
                old = there.get(low)
                same = False
                if old and old['type'] == 2 and v.data_fork(old).size == size:
                    with open(path, 'rb') as s:
                        same = s.read() == v.data_fork(old).read()
            except OSError:
                left.append((name, 'read'))
                continue
            need = -(-size // v.bs) * v.bs + 4096
            if not size:
                left.append((name, 'empty'))
            elif same:
                if not words:
                    left.append((name, 'there'))
            elif old and (not words or old['type'] != 2):
                left.append((name, 'same'))
            elif any(n.lower() == low for _p, n, _s, _o in todo):
                left.append((name, 'same'))
            elif need > room:
                left.append((name, 'room'))
            else:
                room -= need
                todo.append((path, name, size, old['name'] if old else None))

    def batch(part):
        def work(c):
            c.folder(FOLDER, 501, 501)
            for path, name, _size, old in part:
                try:
                    with open(path, 'rb') as s:
                        data = s.read()
                except OSError:
                    left.append((name, 'read'))
                    continue
                if old:
                    c.delete(FOLDER + '/' + old)
                try:
                    c.file(FOLDER + '/' + name, data, 501, 501, 0o644)
                except hfs_edit.Refused:        # it grew, or room only in too many small pieces
                    raise Problem('full')
                new.append(name)
        return sum(p[2] for p in part) + 4096, work
    if todo:
        k.change([batch(p) for p in card.packs(todo, lambda t: t[2])], step)
    return new, left


def delete(k, names, step=lambda *_: None):
    """these files, named as on the card; the words of a song go with it"""
    def work(c):
        have = {r['name'] for r in files_of(c.v)}
        gone = set(names)
        if not gone <= have:
            raise Problem('changed')
        songs = {stem(n) for n in gone if not n.lower().endswith(WORDS)}
        stay = {stem(n) for n in have - gone if not n.lower().endswith(WORDS)}
        gone |= {n for n in have if n.lower().endswith(WORDS) and stem(n) in songs - stay}
        try:
            for n in sorted(gone):
                c.delete(FOLDER + '/' + n)
        except hfs_edit.Refused:
            raise Problem('special')
    if names:
        k.change([(1, work)], step)


def copy_out(k, names, folder, step=lambda *_: None):
    """returns the names of the new files; nothing on the PC is overwritten"""
    out = []
    with k.reading() as (_f, v):
        have = {r['name']: r for r in files_of(v)}
        for i, n in enumerate(names):
            step(i, len(names))
            out.append(card.save_new(folder, card.pc_name(n, 'song'), v.data_fork(have[n]).read()))
            for w, r in have.items():
                if w.lower().endswith(WORDS) and stem(w) == stem(n) and w not in names:
                    card.save_new(folder, os.path.splitext(out[-1])[0] + WORDS, v.data_fork(r).read())
    return out
