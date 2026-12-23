#!/usr/bin/env python3
"""Create an exclusive local RUN55 image; preserve RUN54 and every Apple binary."""
from pathlib import Path
import ast,hashlib,json,os,plistlib,shutil,struct,subprocess,sys
BASE=Path('/workspace/HD2')
SOURCE=BASE/'Build e consegne/HD2 - RUN54 - SBLOCCO ACCOUNTS/BUILD COMPLETA/ios6/ROOTFS.HFS'
SOURCE_SHA='0244a7f2092fac2121ff7da1f9bbe0e9313c51493b84a2d5b8c25ba6e749d031'
SETTINGS='Applications/Preferences.app/Settings.plist'
BUNDLE='System/Library/PreferenceBundles/HD2WiFiSettings.bundle'
def sha(p):
 with Path(p).open('rb')as f:return hashlib.file_digest(f,'sha256').hexdigest()
def catalog_helpers():
 # Reuse only the existing bounded record reader, never execute its script.
 helper=BASE/'private-reference/analysis/ios6-run41-runtime-integrity-20261017/enable-sandboxd.py'
 node=next(n for n in ast.parse(helper.read_text()).body if isinstance(n,ast.FunctionDef)and n.name=='record')
 ns={'struct':struct};exec(compile(ast.Module(body=[node],type_ignores=[]),'catalog-reader','exec'),ns)
 code=ast.unparse(node);code=code[:code.index('    parts = path.strip')]+'    return rows\n';scope={'struct':struct};exec(code,scope)
 return ns['record'],scope['record'],sha(helper)
def inventory(image,allrows):
 with image.open('rb')as f:
  f.seek(1064);bs=struct.unpack('>I',f.read(4))[0];rows=allrows(f,'/');byid={r[3]:r for r in rows};result={}
  for row in rows:
   if row[2]!=2:continue
   parts=[row[1]];parent=row[0];seen=set()
   while parent!=2:
    assert parent not in seen;seen.add(parent);r=byid[parent];parts.append(r[1]);parent=r[0]
   path='/'+ '/'.join(reversed(parts));size=struct.unpack_from('>Q',row[4],88)[0];left=size;h=hashlib.sha256()
   for i in range(8):
    a,n=struct.unpack_from('>II',row[4],104+i*8)
    if n:f.seek(a*bs);take=min(left,n*bs);data=f.read(take);assert len(data)==take;h.update(data);left-=take
   assert left==0,('inline extent incomplete',path)
   result[path]={'bytes':size,'data_sha256':h.hexdigest(),'permissions':row[4][32:48].hex(),'finder_info':row[4][48:80].hex(),'resource_fork':row[4][168:248].hex()}
  return result

def create(out,bundle):
 out,bundle=Path(out).resolve(),Path(bundle).resolve()
 if out.exists()or not out.parent.is_dir()or out.is_relative_to('/Volumes')or out.is_relative_to('/dev'):raise ValueError('new local directory required')
 assert sha(SOURCE)==SOURCE_SHA
 manifest=json.loads((bundle.parent/'BUILD.json').read_text());assert sha(bundle/'HD2WiFiSettings')==manifest['binary_sha256']
 for name,digest in manifest['resources'].items():assert sha(bundle/name)==digest
 out.mkdir();target=out/'ROOTFS.HFS';subprocess.run(['/bin/cp','-c',str(SOURCE),str(target)],check=True)
 record,allrows,reader_sha=catalog_helpers()
 with SOURCE.open('rb')as f:original_metadata=record(f,SETTINGS)[4][32:80]
 assert not original_metadata[9]&0x20,'do not restore compressed flag onto a rewritten plist'
 mount=out/'mount';mount.mkdir();result=subprocess.run(['hdiutil','attach','-plist','-readwrite','-owners','off','-nobrowse','-imagekey','diskimage-class=CRawDiskImage','-mountpoint',str(mount),str(target)],check=True,capture_output=True)
 device=next(e['dev-entry']for e in plistlib.loads(result.stdout)['system-entities']if e.get('mount-point')==str(mount))
 try:
  original=(mount/SETTINGS).read_bytes();(out/'Settings.plist.original').write_bytes(original);data=plistlib.loads(original)
  rows=[r for r in data['items']if r.get('id')=='WIFI'];assert len(rows)==1;row=rows[0];(out/'WIFI-ROW-BEFORE.json').write_text(json.dumps(row,indent=2)+'\n')
  assert row['bundle']=='AirPortSettings'and row['detail']=='APNetworksController'and row['get']=='wifiNetwork:'
  row['bundle']='HD2WiFiSettings';row['detail']='HD2WiFiController';del row['get']
  (mount/SETTINGS).write_bytes(plistlib.dumps(data,fmt=plistlib.FMT_BINARY if original.startswith(b'bplist')else plistlib.FMT_XML,sort_keys=False))
  destination=mount/BUNDLE;destination.mkdir(mode=0o755);destination.chmod(0o755)
  for name in ['HD2WiFiSettings','Info.plist','Root.plist']:
   with (destination/name).open('xb')as f:f.write((bundle/name).read_bytes())
   (destination/name).chmod(0o755 if name=='HD2WiFiSettings'else 0o644)
 finally:subprocess.run(['hdiutil','detach',device],check=True)
 with target.open('r+b')as f:
  r=record(f,SETTINGS);f.seek(r[5]+32);f.write(original_metadata)
  rows=allrows(f,'/');byid={r[3]:r for r in rows}
  for row in rows:
   if row[3]==2:continue # HFS volume-root record has parent1, outside its own tree.
   parts=[row[1]];parent=row[0]
   while parent!=2:
    parentrow=byid[parent];parts.append(parentrow[1]);parent=parentrow[0]
   path='/'.join(reversed(parts))
   if path==BUNDLE or path.startswith(BUNDLE+'/'):f.seek(row[5]+32);f.write(struct.pack('>II',0,0))
  bundle_parent=record(f,BUNDLE+'/Info.plist')[0];bundle_folder=next(r[4]for r in allrows(f,'/')if r[2]==1 and r[3]==bundle_parent)
  for relative,mode in [(BUNDLE,0o755)]+[(BUNDLE+'/'+name,0o755 if name=='HD2WiFiSettings'else 0o644)for name in ['HD2WiFiSettings','Info.plist','Root.plist']]:
   item=(bundle_folder if relative==BUNDLE else record(f,relative)[4]);assert struct.unpack_from('>II',item,32)==(0,0);assert struct.unpack_from('>H',item,42)[0]&0o777==mode,(relative,item[32:48].hex())
  f.flush();os.fsync(f.fileno())
 before,after=inventory(SOURCE,allrows),inventory(target,allrows);extra=set(after)-set(before);missing=set(before)-set(after)
 assert extra=={'/'+BUNDLE+'/'+n for n in ['HD2WiFiSettings','Info.plist','Root.plist']}and not missing,(extra,missing)
 changed=[k for k,v in before.items()if after[k]!=v];assert changed==['/'+SETTINGS],changed
 for key in ['permissions','finder_info','resource_fork']:assert before['/'+SETTINGS][key]==after['/'+SETTINGS][key],key
 for name in ['HD2WiFiSettings','Info.plist','Root.plist']:assert after['/'+BUNDLE+'/'+name]['data_sha256']==sha(bundle/name)
 patches=[];inverse=[];offset=0;forward=hashlib.sha256();backward=hashlib.sha256()
 with SOURCE.open('rb')as a,target.open('rb')as b:
  while True:
   x,y=a.read(1<<20),b.read(1<<20)
   if not x:assert not y;break
   assert len(x)==len(y);p=0;f=bytearray(x);r=bytearray(y)
   while p<len(x):
    if x[p]==y[p]:p+=1;continue
    end=p+1
    while end<len(x)and x[end]!=y[end]:end+=1
    old,new=x[p:end].hex(),y[p:end].hex();patches.append({'offset':offset+p,'old':old,'new':new});inverse.append({'offset':offset+p,'old':new,'new':old});f[p:end]=y[p:end];r[p:end]=x[p:end];p=end
   assert f==y and r==x;forward.update(f);backward.update(r);offset+=len(x)
 output_sha=sha(target);assert backward.hexdigest()==SOURCE_SHA and forward.hexdigest()==output_sha and sha(SOURCE)==SOURCE_SHA
 meta={'input_sha256':SOURCE_SHA,'output_sha256':output_sha,'bytes':offset,'changed_existing_files':changed,'added_files':sorted(extra),'previous_files_unchanged':len(before)-1,'original_file_count':len(before),'original_settings_metadata_preserved':True,'apple_executables_cache_unchanged':True,'scope':'Redirect Settings Wi-Fi row to owned read-only status PreferenceBundle; retain original Apple binaries/resources','physical_sd_written':False,'catalog_reader_sha256':reader_sha}
 for name,body in [('DELTA.json',dict(meta,patches=patches)),('INVERSE.json',{'input_sha256':output_sha,'output_sha256':SOURCE_SHA,'bytes':offset,'patches':inverse})]: (out/name).write_text(json.dumps(body,indent=1)+'\n')
 meta.update(delta_runs=len(patches),delta_bytes=sum(len(x['new'])//2 for x in patches),forward_inverse_verified=True,bundle=manifest)
 (out/'BUILD.json').write_text(json.dumps(meta,indent=2)+'\n');return meta
if __name__=='__main__':
 if len(sys.argv)!=3:raise SystemExit('create_rootfs.py NEW_LOCAL_DIRECTORY BUILT_BUNDLE')
 print(json.dumps(create(sys.argv[1],sys.argv[2]),indent=2))
