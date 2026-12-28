"""find_talk.py FILE.jsonl REGEX [MAX]   searches a chat record line by line (never the whole of it in memory) and prints short pieces around each hit"""
import ctypes
import json
import re
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.stdout.reconfigure(encoding='utf-8', errors='replace')
want, left = re.compile(sys.argv[2], re.I), int(sys.argv[3]) if len(sys.argv) > 3 else 60


def texts(x, who):
    if isinstance(x, str):
        yield who, x
    elif isinstance(x, list):
        for y in x:
            yield from texts(y, who)
    elif isinstance(x, dict):
        kind = x.get('type', '')
        for k in ('text', 'content', 'input', 'command', 'prompt', 'message', 'file_path', 'description'):
            if k in x:
                yield from texts(x[k], who + ('/' + kind if kind else '') if k != 'message' else who)


for n, line in enumerate(open(sys.argv[1], encoding='utf-8', errors='replace')):
    if not want.search(line) and '\\u' not in line:
        continue
    try:
        o = json.loads(line)
    except ValueError:
        continue
    seen = set()
    for who, t in texts(o.get('message') or o.get('content') or '', o.get('type', '?')):
        for m in want.finditer(t):
            piece = ' '.join(t[max(0, m.start() - 130):m.end() + 170].split())
            if piece[:60] in seen:
                continue
            seen.add(piece[:60])
            print(n, (o.get('timestamp') or '')[5:16], who, '|', piece)
            left -= 1
            if len(seen) > 2:
                break
        if left < 0 or len(seen) > 2:
            break
    if left < 0:
        break
