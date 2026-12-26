import re, sys
sys.path.insert(0, sys.argv[1])
import names
n = names.Names(0xab000, 0x35a9000)
t = open(sys.argv[2], encoding='utf-8-sig').read()
for m in re.finditer(r'tid=(\w+) st=(\w+) wev=(\w+) pc=(\w+) lr=(\w+).*? r0=(\w+).*?bt=([\w,]+)', t):
    fr = [m[4], m[5]] + m[7].split(',')
    print('T', m[1], 'st', m[2], 'wev', m[3], ' < '.join(n(int(x, 16)) for x in fr[:14]))
    if len(sys.argv) > 3: break
