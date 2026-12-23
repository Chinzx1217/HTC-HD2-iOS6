"""card_sound.py TARGET [--write]   TARGET = the mounted card like G:, a ROOTFS.HFS, or the emulator's card image.
All sound changes of ios6\\ROOTFS.HFS in the right order: five layers, then the Music player and the song.
Every old byte of all five layers is checked before anything is written; a layer that is
already there is skipped. Without --write nothing is changed. The kernel is not touched."""
import json
import os
import subprocess
import sys
import tempfile

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\wifi-panel\tools', W + r'\bt-rootfs\tools']
import bt_enable_daemons  # noqa: E402
import hfs  # noqa: E402
import rootfs_patch as rp  # noqa: E402

OUT = W + r'\audio-hal\out' + '\\'
LAYERS = ['layers2\\1-enable.json', 'layers2\\2-ondemand\\ROOTFS-DELTA.json', 'sound-restore\\ROOTFS-DELTA.json',
          'null-slot\\ROOTFS-DELTA.json', 'springboard-sound\\ROOTFS-DELTA.json']
WORDS = {'old': 'can be applied', 'new': 'already there'}

disk, write = sys.argv[1].rstrip('\\'), '--write' in sys.argv
if len(disk) == 2:
    if not os.path.isfile(disk + r'\XNUNEW\zImage'):
        sys.exit('this is not the HD2 card')
    where = (disk + r'\ios6\ROOTFS.HFS', None)
elif disk.endswith('.HFS'):
    where = (disk, None)
else:
    where = (disk, 'ios6/ROOTFS.HFS')
f, size = rp.open_target(*where, False)
after, todo = {}, []
v = hfs.Volume(f)
done = (v.lookup('/Applications/Music~iphone.app')['cnid'], 'song.mp3') in v.records()


def look(name):
    """(state, bytes) of one layer, on the target with the earlier layers laid over it."""
    delta, state, new_bytes = json.load(open(name)), set(), {}
    assert delta.get('bytes', size) == size, (name, 'other image size')
    for p in delta['patches']:
        at, old, new = p['offset'], bytes.fromhex(p['old']), bytes.fromhex(p['new'])
        f.seek(at)
        have = bytearray(f.read(len(old)))
        for i in range(len(have)):
            have[i] = after.get(at + i, have[i])
        state.add('old' if have == old else 'new' if have == new else 'other')
        new_bytes.update((at + i, c) for i, c in enumerate(new))
    return state, new_bytes


if done:
    print('the layers were installed before (the song is on the card)')
for name in [] if done else LAYERS:
    path = OUT + name
    state, new_bytes = look(path)
    if state not in ({'old'}, {'new'}) and name == LAYERS[0] and not where[1]:
        print('layer 1 is planned again for this card, this takes some minutes')
        path = os.path.join(tempfile.gettempdir(), 'hd2-enable.json')
        bt_enable_daemons.main(['', where[0], path, 'com.apple.mediaserverd.plist'])
        state, new_bytes = look(path)
    if state not in ({'old'}, {'new'}) and name == LAYERS[1]:       # the size field sits where the record is on this card
        delta = json.load(open(path))
        live = hfs.Volume(rp.Overlay(f, [(at, bytes([c])) for at, c in after.items()]))
        rec = live.lookup('/System/Library/LaunchDaemons/com.apple.mediaserverd.plist')
        delta['patches'][[p['old'] for p in delta['patches']].index('0638')]['offset'] = \
            live.catalog_image_offset(rec['catalog_pos'] + 94)
        delta['patches'].sort(key=lambda p: p['offset'])
        path = os.path.join(tempfile.gettempdir(), 'hd2-ondemand.json')
        json.dump(delta, open(path, 'w'))
        state, new_bytes = look(path)
    if state not in ({'old'}, {'new'}):
        sys.exit('%s DOES NOT FIT %s; nothing written' % (name, state))
    print('%-40s %s' % (name, WORDS[list(state)[0]]))
    after.update(new_bytes)
    if state == {'old'}:
        todo.append(path)
f.close()
if write:
    for path in todo:
        rp.apply(path, *where)
if todo and not write:
    print('CHECK OK. Player and song are checked in the --write run, after the layers')
else:
    sys.exit(subprocess.call([sys.executable, W + r'\music\card_music.py', sys.argv[1]] + (['--write'] if write else [])))
