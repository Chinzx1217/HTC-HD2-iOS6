"""card_share.py TARGET [--old] [--write]   puts Wi-Fi Share (wifishare\\out\\WiFiShare.app, built by build_app.py) as /Applications/WiFiShare.app into ROOTFS.HFS.
The port keeps the start file of Apple's clipboard service (pasteboardd) in LaunchDaemons.disabled, so nothing can be copied from one app to another:
the same file goes into LaunchDaemons too. The service starts only when a program asks for the clipboard.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. Without --write: plan and check only. An older one of ours gets the changed and new files;
accepted are the two that were on cards: A2938C77 (26 Dec, morning) and 59D9F2F4 (26 Dec, afternoon), else it stops.
The files must be those of BUILT.json (tools\\built.py, after build_app.py), and on a real card home must have seen them in iOS: IOS_RUN.json.
--old: the files of before again, from HD2_OLD=FOLDER (HD2_UNDO + ".old" of the writing); also after the phone has run. Needs no boot word.
A drive needs HD2_UNDO=FILE, a new file; run it with out\\b10_step.py, back with tools\\undo.py. With HD2DATA.BIN on the card it stops:
then cell\\calls\\card\\into_storage.py run card_share.py TARGET."""
import json
import os
import plistlib
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
sys.path.append(W + r'\music\ios6\tools')
import steps as s  # noqa: E402
import iosrun  # noqa: E402
import wayback  # noqa: E402

BASE, IDENT, SRC = '/Applications/WiFiShare.app', 'org.htcleo.share', W + r'\wifishare\out\WiFiShare.app'
MAIN, EARLIER = BASE + '/WiFiShare', ('a2938c77', '59d9f2f4')
BUILT = W + r'\wifishare\BUILT.json'
DAEMONS, CLIP = '/System/Library/LaunchDaemons', '/com.apple.UIKit.pasteboardd.plist'
WANT = {'WiFiShare', 'Info.plist', 'page.html', 'Default.png', 'Icon.png', 'Icon@2x.png', 'Icon-Small.png', 'Icon-Small@2x.png'} | \
    {'%s.lproj/%s.strings' % (a, b) for a in ('en', 'ja', 'zh-Hans', 'zh-Hant') for b in ('InfoPlist', 'Localizable')}


def plan(c, args):
    with open(BUILT) as f:
        built = json.load(f)
    if '--old' in args:
        if not os.environ.get('HD2_OLD'):
            s.stop('--old needs HD2_OLD=the folder with the files of before')
        now = s.sha(c.v.read_file(MAIN))
        if now != built['WiFiShare'] and not now.startswith(EARLIER):
            s.stop('the WiFiShare on this card is not from this step')
        return wayback.back(c, [BASE + '/' + p for p in WANT], {MAIN: EARLIER}, s.stop)
    files = {}
    for top, _dirs, names in os.walk(SRC):
        for n in names:
            with open(os.path.join(top, n), 'rb') as f:
                files[os.path.relpath(os.path.join(top, n), SRC).replace('\\', '/')] = f.read()
    if set(files) != WANT:
        s.stop('the built app has other files than expected: %s' % sorted(set(files) ^ WANT))
    if {p: s.sha(b) for p, b in files.items()} != built:
        s.stop('the built app is not the one of BUILT.json')
    iosrun.need(s, W + r'\wifishare\IOS_RUN.json', {p: built[p] for p in ('WiFiShare', 'page.html')})
    assert files['WiFiShare'][:4] == b'\xce\xfa\xed\xfe' and plistlib.loads(files['Info.plist'])['CFBundleIdentifier'] == IDENT
    model = {}
    for kind, path in (('folder', ''), ('program', '/Preferences'), ('file', '/Info.plist')):       # as Apple's own apps
        p = c.v.perms(c.v.lookup('/Applications/Preferences.app' + path))
        model[kind] = p['uid'], p['gid'], p['mode'] & 0o7777
    assert model == {'folder': (0, 80, 0o775), 'program': (0, 80, 0o775), 'file': (0, 80, 0o664)}, model
    if c.look(BASE):
        try:
            ours = plistlib.loads(c.v.read_file(BASE + '/Info.plist')).get('CFBundleIdentifier') == IDENT
        except FileNotFoundError:
            ours = False
        if not ours:
            s.stop('another WiFiShare.app is on the card')
        now = s.sha(c.v.read_file(MAIN)) if c.look(MAIN) else ''
        if now != built['WiFiShare'] and not now.startswith(EARLIER):
            s.stop('WiFiShare on the card is %s, which I do not know' % (now[:8].upper() or 'missing'))
        wayback.keep(c, args, [BASE + '/' + p for p, b in sorted(files.items()) if c.look(BASE + '/' + p) and c.v.read_file(BASE + '/' + p) != b])
    else:
        c.folder(BASE, *model['folder'])
    for d in sorted({p.rsplit('/', 1)[0] for p in files if '/' in p}):
        if not c.look(BASE + '/' + d):
            c.folder(BASE + '/' + d, *model['folder'])
    new = old = 0
    for p, data in sorted(files.items()):
        if not c.look(BASE + '/' + p):
            c.file(BASE + '/' + p, data, *model['program' if p == 'WiFiShare' else 'file'])
            new += 1
        elif c.v.read_file(BASE + '/' + p) != data:
            c.put(BASE + '/' + p, data)
            old += 1
    if not c.look(DAEMONS + CLIP):
        start = c.v.read_file(DAEMONS + '.disabled' + CLIP)
        assert plistlib.loads(start)['ProgramArguments'] == ['/System/Library/Frameworks/UIKit.framework/Support/pasteboardd']
        p = c.v.perms(c.v.lookup(DAEMONS + '/com.apple.SpringBoard.plist'))
        c.file(DAEMONS + CLIP, start, p['uid'], p['gid'], p['mode'] & 0o7777)
        new += 1
    return 'Wi-Fi Share, %d new files, %d changed' % (new, old) if new or old else None


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
