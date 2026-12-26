"""card_autolock.py TARGET [--write] [--apple]   "30 Seconds" on top of Settings > General > Auto-Lock. Data only, no program is changed.
 General.plist             the item AUTOLOCK: 30 s added; the choice is stored where SpringBoard reads it (ManagedConfiguration's file of the
                           effective settings). Apple's way goes through profiled, which this port does not start: the choice was lost.
 General~iphone.strings    34 languages: the new row, and the other rows of the list as whole texts made from Apple's own words
 com.apple.springboard     SBDisableAutoDim off: with it on the home screen never locks by itself. Was it there, "Never" is stored as the present
                           choice, so nothing changes until the owner chooses; without it 1 Minute is the choice, as in SpringBoard's own code
 ConfigurationProfiles/PublicInfo   the folder of that file (mobile)
Everything is edited by key; keys of others in the same files stay. --apple puts the item and the two switches back (texts and folder stay).
TARGET = a ROOTFS.HFS, or the card through cell\\calls\\card\\into_storage.py."""
import os
import plistlib
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(S) + r'\cell\calls\ios')
import steps as s  # noqa: E402

APP = '/Applications/Preferences.app'
SB = '/private/var/mobile/Library/Preferences/com.apple.springboard.plist'
TOP = '/private/var/mobile/Library/ConfigurationProfiles'
STORE = TOP + '/PublicInfo/EffectiveUserSettings.plist'
NEVER = 0x7fffffff                                           # what Apple's Settings itself stores for Never
TIMES = (30, 60, 120, 180, 240, 300, NEVER)
APPLE = {'cell': 'PSLinkListCell', 'detail': 'PSListItemsController', 'label': 'AUTOLOCK', 'get': 'screenLock:', 'set': 'setScreenLock:specifier:',
         'validTitles': ['1_MINUTES', '2_MINUTES', '3_MINUTES', '4_MINUTES', '5_MINUTES', 'NEVER'], 'validValues': [60, 120, 180, 240, 300, -1],
         'deferItemSelection': True}
HALF = {'English': '30 Seconds', 'en_GB': '30 Seconds', 'zh_CN': '30 秒', 'zh_TW': '30 秒', 'Japanese': '30秒', 'ko': '30초',
        'Dutch': '30 seconden', 'French': '30\u00a0secondes', 'German': '30 Sekunden', 'Italian': '30 secondi', 'Spanish': '30 segundos',
        'ar': '٣٠ ثانية', 'ca': '30 segons', 'cs': '30 s', 'da': '30 sekunder', 'el': '30 δευτερόλεπτα', 'fi': '30 sekuntia', 'he': '30 שניות',
        'hr': '30 s', 'hu': '30 másodperc', 'id': '30 Detik', 'ms': '30 Saat', 'no': '30 sekunder', 'pl': '30 s', 'pt': '30 segundos',
        'pt_PT': '30 segundos', 'ro': '30 de secunde', 'ru': '30 сек.', 'sk': '30 sekúnd', 'sv': '30 sekunder', 'th': '30 วินาที',
        'tr': '30 Saniye', 'uk': '30 секунд', 'vi': '30 Giây'}


def name(sec):
    return 'HD2_AUTOLOCK_NEVER' if sec == NEVER else 'HD2_AUTOLOCK_%d' % sec


def value(sec):
    return {'maxInactivity': {'value': sec}}


OURS = {'cell': 'PSLinkListCell', 'detail': 'PSListItemsController', 'label': 'AUTOLOCK', 'id': 'HD2_AUTOLOCK',
        'defaults': '../ConfigurationProfiles/PublicInfo/EffectiveUserSettings', 'key': 'restrictedValue', 'default': value(60),
        'PostNotification': 'com.apple.managedconfiguration.effectivesettingschanged',
        'validTitles': [name(t) for t in TIMES], 'validValues': [value(t) for t in TIMES], 'deferItemSelection': True}


def texts(lang, d):
    out = {name(30): HALF[lang], name(NEVER): d['NEVER']}
    for m in range(1, 6):
        t = d['%d_MINUTES' % m]
        if t.count('%@') != 1:
            s.stop('%s: %d_MINUTES looks different' % (lang, m))
        out[name(60 * m)] = t.replace('%@', '٠١٢٣٤٥'[m] if lang == 'ar' else str(m))
    return out


def binary(d):
    return plistlib.dumps(d, fmt=plistlib.FMT_BINARY, sort_keys=False)


def plan(c, args):
    back, said = '--apple' in args, []
    path = APP + '/General.plist'
    g = plistlib.loads(c.v.read_file(path))
    at = [i for i, x in enumerate(g['items']) if x.get('label') == 'AUTOLOCK']
    want = APPLE if back else OURS
    if len(at) != 1 or g['items'][at[0]] not in (APPLE, OURS):
        s.stop('the item AUTOLOCK in General.plist is not the known one')
    if g['items'][at[0]] != want:
        g['items'][at[0]] = want
        c.put(path, binary(g))
        said.append('list')
    sb = plistlib.loads(c.v.read_file(SB))
    if back:
        if c.look(STORE):
            e = plistlib.loads(c.v.read_file(STORE))
            if 'maxInactivity' in e.get('restrictedValue', {}):
                del e['restrictedValue']['maxInactivity']
                c.put(STORE, binary(e))
                said.append('choice forgotten')
        if sb.get('SBDisableAutoDim') is False:              # only when this script had switched it off
            sb['SBDisableAutoDim'] = True
            c.put(SB, binary(sb))
            said.append('SBDisableAutoDim back')
        return ', '.join(said) or None
    n = 0
    for lang in HALF:
        path = APP + '/%s.lproj/General~iphone.strings' % lang
        d = plistlib.loads(c.v.read_file(path))
        new = texts(lang, d)
        if any(d.get(k) != t for k, t in new.items()):
            c.put(path, binary({**d, **new}))
            n += 1
    if n:
        said.append('texts in %d languages' % n)
    for folder in (TOP, TOP + '/PublicInfo'):
        if not c.look(folder):
            c.folder(folder, 501, 501, 0o755)
            said.append('folder ' + folder.rsplit('/', 1)[1])
    if sb.get('SBDisableAutoDim'):
        sb['SBDisableAutoDim'] = False
        c.put(SB, binary(sb))
        said.append('SBDisableAutoDim out')
        if not c.look(STORE):
            c.file(STORE, binary({'restrictedValue': value(NEVER)}), 501, 501, 0o600)
            said.append('present choice: Never')
    return ', '.join(said) or None


if __name__ == '__main__':
    s.run(__doc__, plan, ('--apple',))
