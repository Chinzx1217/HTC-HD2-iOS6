"""look_vt.py W   what the phone's own cache index says about video decoding (read only)."""
import gzip
import json
import re
import sys
i = json.load(gzip.open(sys.argv[1] + r'\wifi-panel\sdk\ios6-index.json.gz', 'rt', encoding='utf-8'))
print(type(i).__name__, list(i)[:8] if isinstance(i, dict) else len(i))
for k, v in i.items():
    if isinstance(v, dict):
        for lib, s in v.items():
            if re.search(r'VideoToolbox|MediaToolbox|CoreMedia|AVD|VXD|H264|videodec|Celestial|MobileVideo', lib, re.I):
                s = list(s) if not isinstance(s, (str, int)) else [str(s)]
                hit = [x for x in map(str, s) if re.search(r'Decompress|VideoDecoder|RegisterVideo|VTRegister|VTSelect', x)]
                print(k, '|', lib, len(s), hit[:45])
