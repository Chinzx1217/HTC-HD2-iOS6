"""line.py FILE.jsonl [FROM-LINE]   the time line of net2.py as a table: guest ms since the first event shown, PC seconds, connection, event"""
import json
import sys

rows = [json.loads(x) for x in open(sys.argv[1], encoding='utf-8')][int(sys.argv[2]) if len(sys.argv) > 2 else 0:]
g0 = next((r['guest'] for r in rows if r['guest']), 0)
last = {}
for r in rows:
    k = (r['conn'], r['what'])
    if r['what'].endswith(' data'):
        last[k] = last.get(k, 0) + 1
        if last[k] > 3:
            continue
    extra = ' '.join('%s=%s' % (a, b) for a, b in r.items() if a not in ('pc', 'guest', 'what', 'conn'))
    print('%8d  %8.2f  %3s  %-34s %s' % (r['guest'] - g0 if r['guest'] else -1, r['pc'], r['conn'] or '', r['what'], extra))
