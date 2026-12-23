"""Byte delta between two equal-size rootfs images, as offset/old/new runs."""
import sys,json,hashlib
a,b,out=sys.argv[1:4];CH=1<<20;patches=[];ha=hashlib.sha256();hb=hashlib.sha256();off=0
with open(a,'rb') as fa,open(b,'rb') as fb:
    while True:
        x=fa.read(CH);y=fb.read(CH)
        if not x and not y:break
        assert len(x)==len(y);ha.update(x);hb.update(y)
        if x!=y:
            i=0;n=len(x)
            while i<n:
                if x[i]!=y[i]:
                    j=i
                    while j<n and (x[j]!=y[j] or (j+1<n and x[j+1]!=y[j+1]) or (j+2<n and x[j+2]!=y[j+2])):j+=1
                    patches.append({'offset':off+i,'old':x[i:j].hex(),'new':y[i:j].hex()});i=j
                else:i+=1
        off+=len(x)
d={'input_sha256':ha.hexdigest(),'output_sha256':hb.hexdigest(),'bytes':off,'patches':patches,
   'scope':'Claude RUN36: move com.apple.mediaserverd.plist from LaunchDaemons.disabled back to LaunchDaemons (HFS rename only; root:wheel kept)',
   'signature':'no binary or signature change'}
open(out,'w').write(json.dumps(d,indent=1)+'\n');print(len(patches),'runs',sum(len(p['new'])//2 for p in patches),'bytes',d['output_sha256'])
