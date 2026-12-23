#!/usr/bin/env python3
"""Build owned iOS6 ARMv7 DHCP launcher; local output only, never rootfs/SD."""
import argparse,hashlib,importlib.util,json,plistlib,struct,subprocess,sys
from pathlib import Path
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[3]
CACHE=ROOT/"private-reference/ios6-work/dyld_shared_cache_armv7"
# HERE is in an isolated worktree; find the repository-wide evidence root.
if not CACHE.exists():
 ROOT=Path("/workspace/HD2")
 CACHE=ROOT/"private-reference/ios6-work/dyld_shared_cache_armv7"
REPO=HERE.parents[1]
SIGN=REPO/"tools/leo-rootfs/audio-unavailable/legacy_sign.py"
IPCONFIG=ROOT/"private-reference/analysis/ios6-run43-native-battery-20261018/ipconfig-original"
IP_SHA="2972c4735d3934e2b020329cb5ff1638447517e693ba140560d2af9b259870b9"
IDENTIFIER="org.htcleo.wifi-dhcp"
INSTALL="/usr/local/libexec/leo-wifi-dhcp"
CLANG="/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang"
LD="/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/ld"
MODULES={
 "IOKit":dict(suffix="/IOKit",install="/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit",
  symbols=["_IOServiceMatching","_IOServiceGetMatchingService","_IORegistryEntryCreateCFProperty","_IOObjectRelease"]),
 "CoreFoundation":dict(suffix="/CoreFoundation",install="/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation",
  symbols=["_CFGetTypeID","_CFDictionaryGetTypeID","_CFStringGetTypeID","_CFBooleanGetTypeID","_CFNumberGetTypeID",
   "_CFDictionaryGetValue","_CFBooleanGetValue","_CFNumberIsFloatType","_CFNumberGetValue",
   "_CFStringCreateWithCString","_CFStringGetCString","_CFStringGetLength","_CFRelease"]),
 "System":dict(suffix="/libSystem.B.dylib",install="/usr/lib/libSystem.B.dylib",
  symbols=["_posix_spawn","_waitpid","_kill","_sleep","_signal","_syslog","___error","_mach_absolute_time",
   "_mach_timebase_info","_fopen","_fread","_ferror","_fclose","_CC_SHA256","_memcpy","_memset","_exit",
   "___stack_chk_guard","___stack_chk_fail","___udivdi3","___umoddi3","dyld_stub_binder"])
}
def module(path,name):
 spec=importlib.util.spec_from_file_location(name,path);m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m);return m
legacy=module(SIGN,"legacy")
def sign_executable(data):
 assert struct.unpack_from("<4I",data)==(0xfeedface,12,9,2)
 assert not any(c==0x1d for c,p,n in legacy.commands(data))
 out=legacy.add_command(data,struct.pack("<4I",0x1d,16,0,0));off=(len(out)+15)&~15;out+=b"\0"*(off-len(out))
 nc=(off+4095)//4096;ident=IDENTIFIER.encode()+b"\0";ho=48+len(ident);cdlen=ho+20*nc
 cd=bytearray(struct.pack(">9I4BII",0xfade0c02,cdlen,0x20100,2,ho,48,0,nc,off,20,1,0,12,0,0)+ident+b"\0"*(20*nc))
 length=28+len(cd)+8;size=(length+15)&~15
 for c,p,n in legacy.commands(out):
  if c==0x1d:struct.pack_into("<II",out,p+8,off,size)
  if c==1 and bytes(out[p+8:p+24]).rstrip(b"\0")==b"__LINKEDIT":
   fileoff=struct.unpack_from("<I",out,p+32)[0];assert fileoff<=off
   struct.pack_into("<I",out,p+36,off+size-fileoff);struct.pack_into("<I",out,p+28,(off+size-fileoff+4095)&~4095)
 for i in range(nc):cd[ho+i*20:ho+(i+1)*20]=hashlib.sha1(out[i*4096:min((i+1)*4096,off)]).digest()
 blob=struct.pack(">7I",0xfade0cc0,length,2,0,28,65536,28+len(cd))+cd+struct.pack(">II",0xfade0b01,8)
 out+=blob+b"\0"*(size-len(blob));info=legacy.verify_legacy(out)
 assert info["special"]==0 and set(info["blobs"])=={0,65536} and info["flags"]==2
 return bytes(out),info
def evidence():
 x=module(REPO/"tools/forensics/dyldcache_xref.py","xref")
 all_symbols={};images={};exports={}
 for suffix in ("/IOKit","/CoreFoundation","/libSystem.B.dylib","/libcommonCrypto.dylib","/libsystem_c.dylib",
                "/libsystem_kernel.dylib","/libcompiler_rt.dylib","/libdyld.dylib"):
  d,off,segs,sects,syms=x.load(str(CACHE),suffix);all_symbols.update(syms);images[suffix]=[]
  p=off(segs["__TEXT"][0])+28
  for _ in range(struct.unpack_from("<I",d,off(segs["__TEXT"][0])+16)[0]):
   c,n=struct.unpack_from("<II",d,p)
   if c in (12,13,0x8000001f):
    q=p+struct.unpack_from("<I",d,p+8)[0];images[suffix].append(dict(command=hex(c),path=d[q:d.index(0,q)].decode()))
   p+=n
  for sym,(a,thumb) in syms.items():exports.setdefault(sym,dict(image=suffix,vm=hex(a),thumb=thumb))
 for m in MODULES.values():
  assert any(v["command"]=="0xd" and v["path"]==m["install"] for v in images[m["suffix"]])
  for sym in m["symbols"]:assert sym in all_symbols,("original cache missing symbol",sym)
 return dict(scope="local original-cache symbol/load-command parsing only; no target execution",
  images=images,required_exports={sym:exports[sym]for m in MODULES.values()for sym in m["symbols"]})
def build(out):
 out=Path(out).resolve();allowed=ROOT/"private-reference/analysis/ios6-run43-wifi-dhcp-20261019"
 assert out.is_relative_to(allowed) and not out.exists(),"new output under own analysis directory required"
 original=IPCONFIG.read_bytes();assert len(original)==48352 and hashlib.sha256(original).hexdigest()==IP_SHA
 out.mkdir(parents=True);stubs=out/"stubs";stubs.mkdir();empty=out/"empty-sysroot";empty.mkdir()
 ev=evidence();(out/"CACHE-EVIDENCE.json").write_text(json.dumps(ev,indent=2)+"\n")
 for name,m in MODULES.items():
  (stubs/("lib"+name+".tbd")).write_text("--- !tapi-tbd-v3\narchs: [ armv7 ]\nplatform: ios\ninstall-name: "+m["install"]+
   "\nexports:\n  - archs: [ armv7 ]\n    symbols: [ "+", ".join(m["symbols"])+" ]\n...\n")
 commands=[];objects=[]
 for source in ("policy.c","daemon.c","entry.c"):
  obj=out/(source+".o");objects.append(str(obj))
  command=[CLANG,"-target","armv7-apple-ios6.0","-isysroot",str(empty),"-nostdinc","-marm","-std=c11",
   "-ffreestanding","-fno-builtin","-fPIE","-fstack-protector-strong","-Oz","-Wall","-Wextra","-Werror",
   "-I",str(HERE),"-c",str(HERE/source),"-o",str(obj)]
  commands.append(command);subprocess.run(command,check=True)
 unsigned=out/"leo-wifi-dhcp.unsigned";signed=out/"leo-wifi-dhcp"
 command=[LD,"-arch","armv7","-ios_version_min","6.0","-pie","-e","_leo_dhcp_start","-no_adhoc_codesign",
  "-headerpad","0x1000","-L",str(stubs),"-lIOKit","-lCoreFoundation","-lSystem","-o",str(unsigned)]+objects
 commands.append(command);subprocess.run(command,check=True)
 data,info=sign_executable(unsigned.read_bytes());signed.write_bytes(data);signed.chmod(0o755)
 assert struct.unpack_from("<I",data,24)[0]&0x200000,"PIE required"
 assert bytes.fromhex(IP_SHA) in data
 subprocess.run(["/usr/bin/codesign","--verify","--strict",str(signed)],check=True)
 loads=[];symbol_names=[];symtab=None
 for c,p,n in legacy.commands(data):
  if c==12:
   q=p+struct.unpack_from("<I",data,p+8)[0];loads.append(data[q:data.index(0,q)].decode())
  if c==2:symtab=struct.unpack_from("<4I",data,p+8)
 assert loads==[m["install"]for m in MODULES.values()]
 so,ns,stro,_=symtab
 for i in range(ns):
  ix,t,se,desc,val=struct.unpack_from("<IBBHI",data,so+12*i)
  if (t&14)==0 and ix:symbol_names.append(data[stro+ix:data.index(0,stro+ix)].decode())
 known={sym for m in MODULES.values()for sym in m["symbols"]}
 assert set(symbol_names)<=known,("unexpected imports",set(symbol_names)-known)
 job=plistlib.loads((HERE/"com.htcleo.wifi-dhcp.plist").read_bytes());assert job["ProgramArguments"]==[INSTALL]
 (out/"com.htcleo.wifi-dhcp.plist").write_bytes(plistlib.dumps(job))
 report=dict(output=str(signed),install=INSTALL,sha256=hashlib.sha256(data).hexdigest(),cdhash=hashlib.sha1(info["blobs"][0]).hexdigest(),
  identifier=IDENTIFIER,flags=2,format="MH_EXECUTE ARMv7 iOS6 PIE; SHA1 ad-hoc v0x20100, empty CMS, zero entitlements",
  imports=sorted(symbol_names),loads=loads,ipconfig_sha256=IP_SHA,ipconfig_bytes=48352,commands=commands,
  sources={p.name:hashlib.sha256(p.read_bytes()).hexdigest()for p in HERE.iterdir()if p.suffix in (".c",".h",".plist")},
  codesign_verify_strict=True,helper_executed=False,rootfs_modified=False)
 (out/"BUILD.json").write_text(json.dumps(report,indent=2)+"\n");print(json.dumps(report,indent=2))
if __name__=="__main__":
 p=argparse.ArgumentParser(description=__doc__);p.add_argument("new_output_dir");build(p.parse_args().new_output_dir)
