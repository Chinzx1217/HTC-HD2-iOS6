"""New local f46-derived image only. Never access a physical volume/device."""
from pathlib import Path
import argparse,hashlib,json,os,subprocess
from read_hfs_member import locate
import patch_springboard,patch_cache,patch_backboard
BASE_SHA='f46e24a13d6f3a9ee204717ae39bb43caadf6da733ac6f34aaf8be48c43786eb'
def sha(p):
 h=hashlib.sha256()
 with p.open('rb') as f:
  while b:=f.read(4<<20):h.update(b)
 return h.hexdigest()
def changes(old,new):
 assert len(old)==len(new);i=0
 while i<len(old):
  if old[i]==new[i]:i+=1;continue
  a=i
  while i<len(old) and old[i]!=new[i]:i+=1
  yield a,old[a:i],new[a:i]
def build(source,new_output):
 source=Path(source).resolve();out=Path(new_output).resolve()
 if any(str(p).startswith('/Volumes/') or str(p).startswith('/dev/') for p in (source,out)):raise ValueError('physical media forbidden')
 if out.exists() or not source.is_file() or source.stat().st_size!=1782611968 or sha(source)!=BASE_SHA:raise ValueError('new output and pinned f46 source required')
 out.mkdir(parents=True);target=out/'ROOTFS.HFS';subprocess.run(['/bin/cp','-c',str(source),str(target)],check=True);edits=[];files=[]
 paths=[('/System/Library/CoreServices/SpringBoard.app/SpringBoard',patch_springboard.patch),('/System/Library/Caches/com.apple.dyld/dyld_shared_cache_armv7',patch_cache.patch),('/usr/libexec/backboardd',lambda b:patch_backboard.patch(b,locate(f,path='/System/Library/CoreServices/SpringBoard.app/SpringBoard')[0]))]
 with target.open('r+b') as f:
  for path,patch in paths:
   old,translate=locate(f,path=path);new=patch(old);backup=out/(Path(path).name+'.original');backup.write_bytes(old)
   for pos,a,b in changes(old,new):
    off=translate(pos)
    if translate(pos+len(a)-1)!=off+len(a)-1:raise ValueError('delta crosses noncontiguous extent')
    f.seek(off)
    if f.read(len(a))!=a:raise ValueError('old bytes changed')
    f.seek(off);f.write(b);edits.append({'offset':off,'old':a.hex(),'new':b.hex()})
   files.append({'path':path,'before':hashlib.sha256(old).hexdigest(),'after':hashlib.sha256(new).hexdigest(),'bytes_changed':sum(len(a) for _,a,_ in changes(old,new))})
   actual,_=locate(f,path=path)
   if actual!=new:raise ValueError('HFS member verification failed')
  f.flush();os.fsync(f.fileno())
 output=sha(target);delta={'input_sha256':BASE_SHA,'output_sha256':output,'bytes':target.stat().st_size,'patches':edits,'scope':'Pair with a kernel enforcing the approved new SpringBoard identity (RUN38); mediaserverd remains disabled (stock f46). SpringBoard seven local system-sound imports + PhotoLibrary Add/Remove completion imports return native -1500 unavailable. Shared audio connect helper returns its native -1 failure in known no-audio profile, caller error/cleanup paths retained. Backboardd exact approved SpringBoard CDHash pin updated; all original audit and entitlement checks remain. No audio completion, sandbox/TCC/entitlement or Apple signature fabrication. Phone test required.'}
 (out/'DELTA.json').write_text(json.dumps(delta,indent=2)+'\n');inv=dict(delta,input_sha256=output,output_sha256=BASE_SHA,patches=[dict(e,old=e['new'],new=e['old']) for e in edits]);(out/'INVERSE.json').write_text(json.dumps(inv,indent=2)+'\n');report={'rootfs_sha256':output,'files':files,'status':'local candidate, requires QEMU regression and phone verification','physical_sd_access':False};(out/'BUILD.json').write_text(json.dumps(report,indent=2)+'\n');return report
if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('source_f46');p.add_argument('new_output_dir');a=p.parse_args();print(json.dumps(build(a.source_f46,a.new_output_dir),indent=2))
