r"""card_home.py G:|ROOTFS.HFS [--kernel ZIMAGE] [--write] [--old]
usr\lib\leo-search.dylib -> home1228\out. On the card may be 04D7F2FA (winkey\screen\out) or F3CCC140 (keyvib2\out2). It is
voice\tools\card_home.py itself with these files; its rules apply (check without --write, HD2_UNDO, read back). --old puts 04D7F2FA back.
The kernel must have home1228\apply.py in it, so --kernel is demanded: an older kernel leaves the library out (no Windows key, no extras).
With HD2DATA.BIN: cell\calls\card\into_storage.py run."""
import os
import re
import sys

S = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(S)
if '--old' not in sys.argv and '--kernel' not in sys.argv:
    sys.exit(__doc__)
HOME = W + r'\voice\tools\card_home.py'
with open(S + r'\out\SHA256', encoding='ascii') as f:
    MADE = f.read().strip()
assert re.fullmatch('[0-9a-f]{64}', MADE)
with open(HOME, encoding='utf-8') as f:
    text = f.read()
for old, new in (
        ("NEW, OLD, OLDER = K + r'\\out2\\leo-search.dylib', K + r'\\out\\leo-search.dylib', W + r'\\winkey\\out2\\leo-search.dylib'",
         "NEW, OLD, OLDER = %r, W + r'\\winkey\\screen\\out\\leo-search.dylib', W + r'\\screenshot\\keyvib2\\out2\\leo-search.dylib'" % (S + r'\out\leo-search.dylib')),
        ("NEW: 'ec164c2fb3ccf7897bdb1ff9e5b298626f4206ee48d792b740dab737308bf392'", 'NEW: %r' % MADE),
        ("OLD: '72cc8ffb78a7d15b10bd0f278f890c2f621e1bd2825beb596a17a0f63be87584'", "OLD: '04d7f2faa355c4f9964e8f0890ac83c5035768970b64bf9b58322484d9e01fc2'"),
        ("OLDER: '8715beefe17c9d086dc861e4552e6939f1d6de09f091ca38cf53a13e3d4eb95a'", "OLDER: 'f3ccc140b466dcbb56121d05ba5ee0c57e624208141e3589cb1e61f3bd8a9156'"),
        ("NEW: 'Voice Control panel, Home closes it everywhere'", "NEW: 'extras of the home screen and the status bar (home1228)'"),
        ("OLD: 'Voice Control panel (voice out)'", "OLD: 'Windows key with the screen off (winkey screen)'"),
        ("OLDER: 'Windows key and Home switch (winkey out2)'", "OLDER: 'key vibration on the search page (keyvib2)'")):
    if text.count(old) != 1:
        sys.exit('STOP: voice\\tools\\card_home.py is not the known one; nothing written')
    text = text.replace(old, new)
exec(compile(text, HOME, 'exec'), {'__name__': '__main__', '__file__': HOME, '__doc__': __doc__})
