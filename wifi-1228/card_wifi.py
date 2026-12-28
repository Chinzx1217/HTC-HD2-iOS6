"""card_wifi.py TARGET [--old] [--write]   Wi-Fi of 28 December: the page with Saved Networks (2 files), leo-wifi-dhcp that joins another saved network by itself,
and the network's name in the first list of Settings (one word in Preferences.app/Settings.plist). Four files, nothing else; no kernel, no boot word.
Through cell\\calls\\card\\into_storage.py. Without --write: plan and check only.
--old: the version of before again, as an ordinary write that also works after the phone has run
(music\\ios6\\tools\\wayback.py; HD2_OLD=FOLDER takes the files kept at the writing)."""
import json
import os
import plistlib
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
sys.path[:0] = [W + r'\cell\calls\ios', W + r'\music\ios6\tools']
import steps as s  # noqa: E402
import wayback  # noqa: E402

BUNDLE, SETTINGS = '/System/Library/PreferenceBundles/HD2WiFiSettings.bundle/', '/Applications/Preferences.app/Settings.plist'


def settings(b):
    """the row Wi-Fi asks Apple's own wifiNetwork: for its value; everything else stays"""
    d = plistlib.loads(b)
    row = [x for x in d['items'] if x.get('id') == 'WIFI']
    if len(row) != 1 or row[0].get('bundle') != 'HD2WiFiSettings':
        s.stop('the row Wi-Fi in Settings.plist is not ours')
    if row[0].get('get') == 'wifiNetwork:':
        return b
    if 'get' in row[0]:
        s.stop('the row Wi-Fi has another getter')
    row[0]['get'] = 'wifiNetwork:'
    return plistlib.dumps(d, fmt=plistlib.FMT_BINARY if b.startswith(b'bplist') else plistlib.FMT_XML, sort_keys=False)


def plan(c, args):
    with open(S + r'\TESTED.json') as f:
        tested = json.load(f)                               # new: name -> sha256, was: name -> [sha256]
    files = {'HD2WiFiSettings': (BUNDLE + 'HD2WiFiSettings', S + r'\page\out\panel-iokit\HD2WiFiSettings.bundle\HD2WiFiSettings'),
             'Info.plist': (BUNDLE + 'Info.plist', S + r'\page\out\panel-iokit\HD2WiFiSettings.bundle\Info.plist'),
             'leo-wifi-dhcp': (s.DAEMON, S + r'\out\daemon\leo-wifi-dhcp')}
    if '--old' in args:
        for name, (path, _here) in files.items():
            if s.sha(c.v.read_file(path)) != tested['new'][name] and s.sha(c.v.read_file(path))[:16] not in tested['was'][name]:
                s.stop(name + ' on this card is one I do not know')
        paths = [path for path, _here in files.values()]
        known = {path: tested['was'][name] for name, (path, _here) in files.items()}
        old = wayback.old_files(paths + [SETTINGS], known, s.stop)
        if SETTINGS in old and c.v.read_file(SETTINGS) not in (old[SETTINGS], settings(old[SETTINGS])):
            s.stop('Settings.plist was changed by something else since; not put back')
        return wayback.back(c, paths + [SETTINGS], known, s.stop)
    todo = {}
    for name, (path, here) in files.items():
        with open(here, 'rb') as g:
            new = g.read()
        if s.sha(new) != tested['new'][name]:
            s.stop(name + ' is not the file that was tested')
        now = c.v.read_file(path)
        if now != new:
            if s.sha(now)[:16] not in tested['was'][name]:
                s.stop('%s on the card is %s, this was made over %s' % (name, s.sha(now)[:8].upper(), ' or '.join(x[:8].upper() for x in tested['was'][name])))
            todo[path] = new
    now = c.v.read_file(SETTINGS)
    if settings(now) != now:
        todo[SETTINGS] = settings(now)
    if not todo:
        return None
    wayback.keep(c, args, list(todo))
    say = []
    for path, new in todo.items():
        say.append('%s %s -> %s' % (path.rsplit('/', 1)[1], s.sha(c.v.read_file(path))[:8].upper(), s.sha(new)[:8].upper()))
        c.put(path, new)
    return ', '.join(say)


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
