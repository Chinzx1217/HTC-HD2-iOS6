"""pack_js.py   repair\\css.js + base.js + page.js -> out\\repair.js (one line of thought per line, no comments, plain ASCII) and out\\repair.inc for inject.c"""
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]

# sites that show less with the repair than without it (test\\shots.js): left alone
LEAVE = ['thestar.com.my']


def lean(t):
    out = []
    for line in t.splitlines():
        line = re.sub(r'\s{2,}//.*$', '', line).strip()
        if line and not line.startswith('//'):
            out.append(line)
    return ''.join('\\u%04x' % ord(c) if ord(c) > 126 else c for c in '\n'.join(out))


def main():
    parts = [lean((HERE / 'repair' / n).read_text('utf-8')) for n in ('css.js', 'base.js', 'page.js')]
    js = '(function(){if(window.top!==window||window.__leoBase||/(?:^|\\.)(?:' + '|'.join(x.replace('.', '\\.') for x in LEAVE) + ')$/.test(location.hostname))return;\n' + '\n'.join(parts) + '\n}());\n'
    (HERE / 'out' / 'repair.js').write_text(js, 'ascii', newline='\n')
    data = js.encode('ascii')
    lines = [', '.join(str(b) for b in data[i:i + 32]) for i in range(0, len(data), 32)]
    (HERE / 'out' / 'repair.inc').write_text('/* made by tools/pack_js.py */\nstatic const unsigned char repair_js[] = {\n' + ',\n'.join(lines) + ', 0 };\n', 'ascii', newline='\n')
    print('repair.js:', len(data), 'bytes')


main()
sys.exit()
