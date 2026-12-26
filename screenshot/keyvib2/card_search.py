"""card_search.py G:|ROOTFS.HFS|RAW-CARD.img [--kernel ZIMAGE] [--write] [--old]
usr\\lib\\leo-search.dylib -> the one of screenshot\\keyvib2\\out2 (key vibration on the search page). On the card may be the file of voice\\out or
voice\\out2. It is voice\\tools\\card_home.py itself, only with these three files; its rules apply (check without --write, HD2_UNDO, read back,
no write while HD2DATA.BIN is there). First the kernel with `apply.py search`, then this file: an older kernel does not use it, and then there is
no Windows key, no smooth search page and no background of the Voice Control panel."""
import os
import sys

ME = os.path.dirname(os.path.abspath(__file__))
HOME = os.path.join(os.path.dirname(os.path.dirname(ME)), 'voice', 'tools', 'card_home.py')
with open(HOME, encoding='utf-8') as f:
    text = f.read()
for old, new in (
        ("NEW, OLD, OLDER = K + r'\\out2\\leo-search.dylib', K + r'\\out\\leo-search.dylib', W + r'\\winkey\\out2\\leo-search.dylib'",
         "NEW, OLD, OLDER = %r, K + r'\\out\\leo-search.dylib', K + r'\\out2\\leo-search.dylib'" % (ME + r'\out2\leo-search.dylib')),
        ("NEW: 'ec164c2fb3ccf7897bdb1ff9e5b298626f4206ee48d792b740dab737308bf392'", "NEW: 'f3ccc140b466dcbb56121d05ba5ee0c57e624208141e3589cb1e61f3bd8a9156'"),
        ("OLDER: '8715beefe17c9d086dc861e4552e6939f1d6de09f091ca38cf53a13e3d4eb95a'", "OLDER: 'ec164c2fb3ccf7897bdb1ff9e5b298626f4206ee48d792b740dab737308bf392'"),
        ("NEW: 'Voice Control panel, Home closes it everywhere'", "NEW: 'key vibration on the search page'"),
        ("OLDER: 'Windows key and Home switch (winkey out2)'", "OLDER: 'Voice Control panel, Home closes it everywhere (voice out2)'")):
    if text.count(old) != 1:
        sys.exit('STOP: voice\\tools\\card_home.py is not the known one; nothing written')
    text = text.replace(old, new)
exec(compile(text, HOME, 'exec'), {'__name__': '__main__', '__file__': HOME, '__doc__': __doc__})
