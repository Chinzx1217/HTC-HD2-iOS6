"""card_share.py TARGET [--write]   puts Wi-Fi Share (wifishare\\out\\WiFiShare.app, built by build_app.py) as /Applications/WiFiShare.app into ROOTFS.HFS.
The port keeps the start file of Apple's clipboard service (pasteboardd) in LaunchDaemons.disabled, so nothing can be copied from one app to another:
the same file goes into LaunchDaemons too. The service starts only when a program asks for the clipboard.
TARGET = the mounted card like G:, or a bare ROOTFS.HFS. Without --write: plan and check only. An older one of ours gets the changed and new files.
A drive needs HD2_UNDO=FILE, a new file; run it with out\\b10_step.py, back with tools\\undo.py. With HD2DATA.BIN on the card it stops:
then cell\\calls\\card\\into_storage.py run card_share.py TARGET."""
import os
import plistlib
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music']
import steps as s  # noqa: E402

BASE, IDENT, SRC = '/Applications/WiFiShare.app', 'org.htcleo.share', W + r'\wifishare\out\WiFiShare.app'
DAEMONS, CLIP = '/System/Library/LaunchDaemons', '/com.apple.UIKit.pasteboardd.plist'
WANT = {'WiFiShare', 'Info.plist', 'page.html', 'Default.png', 'Icon.png', 'Icon@2x.png', 'Icon-Small.png', 'Icon-Small@2x.png'} | \
    {'%s.lproj/%s.strings' % (a, b) for a in ('en', 'ja', 'zh-Hans', 'zh-Hant') for b in ('InfoPlist', 'Localizable')}


def plan(c, _args):
    files = {}
    for top, _dirs, names in os.walk(SRC):
        for n in names:
            with open(os.path.join(top, n), 'rb') as f:
                files[os.path.relpath(os.path.join(top, n), SRC).replace('\\', '/')] = f.read()
    if set(files) != WANT:
        s.stop('the built app has other files than expected: %s' % sorted(set(files) ^ WANT))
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
    s.run(__doc__, plan)
