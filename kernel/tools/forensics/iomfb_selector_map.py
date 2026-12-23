# Maps IOMobileFramebuffer API wrappers -> function-table offset -> internal function -> selector.
# Expects xref-iomfb/image.dis.ann in the current directory. Static only.
import re, bisect
L=open('xref-iomfb/image.dis.ann').read().splitlines()
rx=re.compile(r"^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$")
# 1) exported wrapper -> table offset
wrap={}; cur=None
for l in L:
    m=re.match(r'^([0-9a-f]+) <(_IOMobile[^>+]+)>:',l)
    if m: cur=m.group(2); continue
    if cur and cur not in wrap:
        mm=re.search(r'ldr(?:ne)?(?:\.w)?\s+r\d+,\s+\[r0,\s+#(0x[0-9a-f]+|\d+)\]',l)
        if mm: wrap[cur]=int(mm.group(1),0)
# 2) table stores: function address formed via movw/movt/add pc then str to [rX,#off]
lo={};hi={};regval={};table={}
for l in L:
    m=rx.match(l)
    if not m: continue
    a=int(m.group(1),16);op=m.group(2);args=m.group(3)
    regs=re.findall(r"\b(r\d+|r12|lr)\b",args); imm=re.search(r"#(-?0x[0-9a-f]+|-?\d+)",args)
    if op.startswith('movw') and regs and imm: lo[regs[0]]=int(imm.group(1),0)&0xffff; hi.pop(regs[0],None)
    elif op.startswith('movt') and regs and imm: hi[regs[0]]=int(imm.group(1),0)&0xffff
    elif op.startswith('add') and regs and re.search(r'\bpc\b',args) and regs[0] in lo:
        r=regs[0]; regval[r]=(((hi.get(r,0)<<16)|lo[r])+a+4)&0xffffffff; lo.pop(r,None)
    elif op.startswith('str') and regs and imm and regs[0] in regval:
        off=int(imm.group(1),0); table.setdefault(off,set()).add(regval[regs[0]]&~1)
# 3) call sites -> selectors
sel=[]
for i,l in enumerate(L):
    if '-> _IOConnectCall' in l:
        a=int(l.split(':')[0],16); s=None
        for k in range(i-1,max(0,i-25),-1):
            mm=re.search(r'\bmov(?:s|\.w|w)?\s+r1,\s+#(0x[0-9a-f]+|\d+)',L[k])
            if mm: s=int(mm.group(1),0); break
        sel.append((a,s,'S' if 'Struct' in l else 'scalar'))
targets=sorted({t for v in table.values() for t in v})
def owner(a):
    i=bisect.bisect_right(targets,a)-1
    return targets[i] if i>=0 else None
fsel={}
for a,s,k in sel: fsel.setdefault(owner(a),[]).append((s,k))
for w,off in sorted(wrap.items(),key=lambda x:x[1]):
    fns=table.get(off,set())
    print("%-48s +0x%-4x -> %s"%(w,off,", ".join("%x:%s"%(f,sorted(set(fsel.get(f,[])))) for f in sorted(fns)) or "?"))
