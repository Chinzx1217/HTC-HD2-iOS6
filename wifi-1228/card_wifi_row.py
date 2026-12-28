"""card_wifi_row.py TARGET [--old] [--write]   the row Wi-Fi in the first list of Settings is empty again instead of a wrong "Off" (28 December 2026).
Takes only the word get out of Preferences.app/Settings.plist: 46B088DE -> 11B4AE95, one file. Page, Saved Networks and daemon stay.
Wanted until the kernel's driver answers SIOCGIFMEDIA as Wi-Fi (kernel\\apply.py, boot word leo_wifi_media=1).
Through cell\\calls\\card\\into_storage.py. Without --write: plan and check only.
--old: puts the word in again (11B4AE95 -> 46B088DE), for the day that kernel is on the phone.
Do not run card_wifi.py after this one: it would put the word in as well."""
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
sys.path[:0] = [W + r'\cell\calls\ios', S]
import steps as s  # noqa: E402
import card_wifi  # noqa: E402

WITH, WITHOUT = '46b088de27d22455', '11b4ae958438b9ca'


def without(b):
    import plistlib
    d = plistlib.loads(b)
    row = [x for x in d['items'] if x.get('id') == 'WIFI']
    if len(row) != 1 or row[0].pop('get', None) != 'wifiNetwork:':
        s.stop('the row Wi-Fi in Settings.plist is not as expected')
    return plistlib.dumps(d, fmt=plistlib.FMT_BINARY, sort_keys=False)


def plan(c, args):
    now = c.v.read_file(card_wifi.SETTINGS)
    have, want = s.sha(now)[:16], WITH if '--old' in args else WITHOUT
    if have == want:
        return None
    if have not in (WITH, WITHOUT):
        s.stop('Settings.plist on the card is %s, this was made over %s' % (have[:8].upper(), WITH[:8].upper()))
    new = card_wifi.settings(now) if '--old' in args else without(now)
    if s.sha(new)[:16] != want:
        s.stop('the result is not the known file')
    c.put(card_wifi.SETTINGS, new)
    return 'Settings.plist %s -> %s' % (have[:8].upper(), want[:8].upper())


if __name__ == '__main__':
    s.run(__doc__, plan, ('--old',))
