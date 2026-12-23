# Usage: iokit_selectors.py <annotated disassembly>. Lists IOConnectCall* selectors (r1) and r3. Static only.
import re, sys
lines=open(sys.argv[1]).read().splitlines()
func=None; res=[]
for i,l in enumerate(lines):
    m=re.match(r'^([0-9a-f]+) <(.+)>:',l)
    if m: func=m.group(2)
    if '-> _IOConnectCall' in l:
        kind=l.split('-> _IOConnectCall')[1].strip()
        sel=cnt=None
        for k in range(i-1,max(0,i-25),-1):
            p=lines[k]
            if re.match(r'^([0-9a-f]+) <',p): break
            if sel is None:
                mm=re.search(r'\bmov(?:s|\.w|w)?\s+r1,\s+#(0x[0-9a-f]+|\d+)',p)
                if mm: sel=int(mm.group(1),0)
            if cnt is None:
                mm=re.search(r'\bmov(?:s|\.w|w)?\s+r3,\s+#(0x[0-9a-f]+|\d+)',p)
                if mm: cnt=int(mm.group(1),0)
        res.append((sel,kind,cnt,l.split(':')[0].strip(),func))
for sel,kind,cnt,a,f in sorted(res,key=lambda x:(x[0] is None, x[0] or 0)):
    print("sel %-4s %-14s r3=%-4s at %s in %s"%(sel,kind,cnt,a,f))
