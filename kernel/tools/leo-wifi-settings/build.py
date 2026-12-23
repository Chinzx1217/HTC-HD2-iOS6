#!/usr/bin/env python3
"""Build the owned status-only iOS6 PreferenceBundle, never install it."""
import argparse,hashlib,importlib.util,json,struct,subprocess,shutil
from pathlib import Path
HERE=Path(__file__).resolve().parent
REPO=HERE.parents[1]
BASE=Path('/workspace/HD2')
CACHE=BASE/'private-reference/ios6-work/dyld_shared_cache_armv7'
CLANG='/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang'
LD='/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/ld'
INSTALL='/System/Library/PreferenceBundles/HD2WiFiSettings.bundle/HD2WiFiSettings'
def module(name,path):
 s=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(s);s.loader.exec_module(m);return m
legacy=module('wifi_ui_legacy',REPO/'tools/leo-rootfs/audio-unavailable/legacy_sign.py')
def inspect(data):
 sections=[];symbols={};undefined=[]
 for cmd,p,n in legacy.commands(data):
  if cmd==1:
   for i in range(struct.unpack_from('<I',data,p+48)[0]):
    q=p+56+68*i;name=data[q:q+16].split(b'\0')[0];address,size,offset=struct.unpack_from('<3I',data,q+32);sections.append((name,address,size,offset))
  if cmd==2:so,count,st,ss=struct.unpack_from('<4I',data,p+8)
 for i in range(count):
  ix,t,section,desc,value=struct.unpack_from('<IBBHI',data,so+12*i)
  if not ix:continue
  name=data[st+ix:data.index(0,st+ix)].decode()
  if t&14==0:undefined.append(name)
  if t&14==14 and section and sections[section-1][0]==b'__text':symbols[value&~1]=(name,bool(desc&8))
 methods={a:(name,thumb)for a,(name,thumb)in symbols.items()if name.startswith('-[HD2WiFiController ')}
 found={}
 for name,address,size,offset in sections:
  if name!=b'__objc_const':continue
  for at in range(0,size-3,4):
   value=struct.unpack_from('<I',data,offset+at)[0]
   if value&~1 in methods:
    symbol,thumb=methods[value&~1];assert not thumb and not value&1,(symbol,value,thumb);found[symbol]=hex(value)
 assert len(found)>=7,found
 return sorted(set(undefined)),found

def build(out):
 out=Path(out).resolve()
 if out.exists() or out.is_relative_to('/Volumes') or out.is_relative_to('/dev'):raise ValueError('new local output required')
 out.mkdir(parents=True);empty=out/'empty-sysroot';empty.mkdir();stubs=out/'stubs';stubs.mkdir()
 (stubs/'libSystem.tbd').write_text('--- !tapi-tbd-v3\narchs: [ armv7 ]\nplatform: ios\ninstall-name: /usr/lib/libSystem.B.dylib\nexports:\n  - archs: [ armv7 ]\n    symbols: [ dyld_stub_binder ]\n...\n')
 commands=[];objects=[]
 for source in [HERE/'pane.m',HERE/'model.c',HERE.parent/'leo-wifi-dhcp/policy.c']:
  obj=out/(source.name+'.o');objects.append(str(obj));command=[CLANG,'-target','armv7-apple-ios6.0','-isysroot',str(empty),'-nostdinc','-marm','-fPIC','-fno-stack-protector','-O1','-Wall','-Wextra','-Werror','-I',str(HERE),'-I',str(HERE.parent/'leo-wifi-dhcp')]
  command+=['-fno-objc-arc','-fobjc-exceptions']if source.suffix=='.m'else['-std=c99','-ffreestanding']
  command+=['-c',str(source),'-o',str(obj)];commands.append(command);subprocess.run(command,check=True)
 unsigned=out/'HD2WiFiSettings.unsigned';command=[LD,'-arch','armv7','-dylib','-ios_version_min','6.0','-undefined','dynamic_lookup','-no_adhoc_codesign','-headerpad','0x1000','-L',str(stubs),'-lSystem','-install_name',INSTALL,'-current_version','1.0.0','-compatibility_version','1.0.0','-o',str(unsigned)]+objects
 commands.append(command);subprocess.run(command,check=True)
 data=legacy.sign_helper(unsigned.read_bytes(),'org.htcleo.preferences.wifi');info=legacy.verify_legacy(data);assert info['special']==0 and set(info['blobs'])=={0,65536}
 imports,callbacks=inspect(data);xref=module('wifi_ui_cache',REPO/'tools/forensics/dyldcache_xref.py');available={}
 for suffix in ['/IOKit','/CoreFoundation','/Foundation','/Preferences','/libobjc.A.dylib','/libSystem.B.dylib','/libsystem_c.dylib','/libsystem_info.dylib','/libsystem_network.dylib','/libdyld.dylib']:
  _,_,_,_,syms=xref.load(str(CACHE),suffix)
  for name,(address,thumb)in syms.items():
   if name in imports:available.setdefault(name,{'image':suffix,'address':hex(address),'thumb':thumb})
 assert set(imports)<=set(available),('imports missing from original cache',set(imports)-set(available))
 bundle=out/'HD2WiFiSettings.bundle';bundle.mkdir();signed=bundle/'HD2WiFiSettings';signed.write_bytes(data);signed.chmod(0o755)
 for name in ['Info.plist','Root.plist']:shutil.copy2(HERE/name,bundle/name)
 # This legacy owned dylib has code-page integrity, not a modern bundle
 # resource envelope. Verify the exact Mach-O outside bundle discovery and
 # separately hash every resource; never claim an Apple or whole-bundle seal.
 bare=out/'HD2WiFiSettings.signed.dylib';bare.write_bytes(data)
 subprocess.run(['/usr/bin/codesign','--verify','--strict',str(bare)],check=True)
 assert bare.read_bytes()==signed.read_bytes()
 report={'bundle':str(bundle),'binary_sha256':hashlib.sha256(data).hexdigest(),'cdhash':hashlib.sha1(info['blobs'][0]).hexdigest(),'legacy_sha1_adhoc_zero_entitlements':True,'validated_arm_objc_callbacks':len(callbacks),'callbacks':callbacks,'imports_verified_in_original_cache':True,'imports':available,'codesign_verify_strict':True,'signature_scope':'Exact Mach-O code only; bundle resources separately SHA256-manifested','resources':{n:hashlib.sha256((bundle/n).read_bytes()).hexdigest()for n in ['Info.plist','Root.plist']},'commands':commands,'runtime_tested':False,'physical_sd_written':False}
 (out/'BUILD.json').write_text(json.dumps(report,indent=2)+'\n');return report
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('output');print(json.dumps(build(p.parse_args().output),indent=2))
