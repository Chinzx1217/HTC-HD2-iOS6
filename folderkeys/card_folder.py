"""card_folder.py G:|ROOTFS.HFS|RAW-CARD.img [--kernel ZIMAGE] [--write] [--old]
usr\\lib\\leo-search.dylib -> folderkeys\\made (the back key closes the keyboard of a folder name). On the card may be F3CCC140 (keyvib2\\out2) or
EC164C2F (voice\\out2). It is voice\\tools\\card_home.py itself, only with these three files; its rules apply (check without --write, HD2_UNDO,
read back). --old puts F3CCC140 back. On a card with HD2DATA.BIN through cell\\calls\\card\\into_storage.py run.
The kernel must have folderkeys\\apply.py in it: an older kernel does not use this file, and then there is no Windows key, no smooth search page,
no key vibration on the home screen. So give --kernel always."""
import os
import re
import sys

ME = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(ME)
HOME = os.path.join(W, 'voice', 'tools', 'card_home.py')
with open(os.path.join(ME, 'made', 'SHA256'), encoding='ascii') as f:
    MADE = f.read().strip()
assert re.fullmatch('[0-9a-f]{64}', MADE)
with open(HOME, encoding='utf-8') as f:
    text = f.read()
for old, new in (
        ("NEW, OLD, OLDER = K + r'\\out2\\leo-search.dylib', K + r'\\out\\leo-search.dylib', W + r'\\winkey\\out2\\leo-search.dylib'",
         "NEW, OLD, OLDER = %r, W + r'\\screenshot\\keyvib2\\out2\\leo-search.dylib', K + r'\\out2\\leo-search.dylib'" % (ME + r'\made\leo-search.dylib')),
        ("NEW: 'ec164c2fb3ccf7897bdb1ff9e5b298626f4206ee48d792b740dab737308bf392'", 'NEW: %r' % MADE),
        ("OLD: '72cc8ffb78a7d15b10bd0f278f890c2f621e1bd2825beb596a17a0f63be87584'", "OLD: 'f3ccc140b466dcbb56121d05ba5ee0c57e624208141e3589cb1e61f3bd8a9156'"),
        ("OLDER: '8715beefe17c9d086dc861e4552e6939f1d6de09f091ca38cf53a13e3d4eb95a'", "OLDER: 'ec164c2fb3ccf7897bdb1ff9e5b298626f4206ee48d792b740dab737308bf392'"),
        ("NEW: 'Voice Control panel, Home closes it everywhere'", "NEW: 'back key closes the keyboard of a folder name'"),
        ("OLD: 'Voice Control panel (voice out)'", "OLD: 'key vibration on the search page (keyvib2)'"),
        ("OLDER: 'Windows key and Home switch (winkey out2)'", "OLDER: 'Voice Control panel, Home closes it everywhere (voice out2)'")):
    if text.count(old) != 1:
        sys.exit('STOP: voice\\tools\\card_home.py is not the known one; nothing written')
    text = text.replace(old, new)
exec(compile(text, HOME, 'exec'), {'__name__': '__main__', '__file__': HOME, '__doc__': __doc__})
