"""Bounded offline relocation of a locally approved genuine Sandbox closure.

No policy registration, native execution, permission grant, or runtime integrity
claim. A caller-supplied policy/kernel digest is a trust decision, never inferred
from a client artifact. The CLI permits only the packaged digest-pinned policy.
"""
from dataclasses import dataclass
import argparse
import hashlib
import json
import re
from pathlib import Path
import struct

MAX_IMAGE=64*1024*1024
POLICY_SHA256='409ecd291e2a83c992e75244603e747c520adf3d8bb82c77c0738d17174f2b74'
PROVIDER={
 0x806781c1:('_leo_photos_copy_entitlements_for_proc','code'),
 0x806785e5:('_leo_photos_copy_signing_identifier_for_cred','code'),
 0x80677d55:('_leo_photos_get_boolean_for_cred','code'),
 0x806876c0:('_leo_photos_amfi_metaclass_global','data'),
 0x80678625:('_leo_photos_copy_seatbelt_profiles','code'),
 0x80678739:('_leo_photos_free_seatbelt_profiles','code'),
 0x80678619:('_leo_photos_initialize_manifest_authority','code'),
}
class ValidationError(ValueError):pass

def require(condition,message):
 if not condition:raise ValidationError(message)
def extent(offset,length,total):return type(offset) is int and type(length) is int and 0<=offset<=total and 0<=length<=total-offset
def word(data,offset):
 require(extent(offset,4,len(data)),'word bounds');return struct.unpack_from('<I',data,offset)[0]
def name16(raw):
 raw=raw.split(b'\0',1)[0]
 require(raw and all(32<=c<127 for c in raw),'segment/section name');return raw.decode('ascii')
def read_bounded(path,maximum=MAX_IMAGE):
 with Path(path).open('rb') as stream:data=stream.read(maximum+1)
 require(len(data)<=maximum,'input file size limit');return data
def identity(data,digest,size=None):
 require(type(data) is bytes and 28<=len(data)<=MAX_IMAGE,'image identity/bounds/type')
 require(type(digest) is str and len(digest)==64 and all(c in '0123456789abcdef' for c in digest),'approved identity format')
 require((size is None or len(data)==size) and hashlib.sha256(data).hexdigest()==digest,'image identity mismatch')
@dataclass(frozen=True)
class Section:
 name:str; segment:str; address:int; size:int; offset:int; flags:int; header:int
 @property
 def kind(self):return 'code' if self.flags&0x80000400 else 'data'
 @property
 def zero(self):return self.flags&255 in (1,12)
@dataclass(frozen=True)
class Segment:
 name:str; address:int; size:int; fileoff:int; filesize:int; maxprot:int; initprot:int; header:int
@dataclass(frozen=True)
class Symbol:
 name:str; address:int; kind:str
class Mach:
 def __init__(self,data,origin=0):
  self.data=data;self.origin=origin;self.segments=[];self.sections=[];self.symbols={};self.dysymtab=None
  require(extent(origin,28,len(data)),'Mach header bounds')
  magic,cpu,subtype,filetype,count,length,flags=struct.unpack_from('<7I',data,origin)
  require(magic==0xfeedface and cpu==12 and filetype in (2,11),'thin ARM32 Mach format')
  require(0<count<=4096 and count*8<=length and extent(origin+28,length,len(data)),'load command extent')
  position=origin+28;end=position+length;symtab=None
  for _ in range(count):
   require(extent(position,8,end),'load command bounds');command,size=struct.unpack_from('<II',data,position)
   require(size>=8 and size%4==0 and extent(position,size,end),'load command bounds')
   if command==1:
    require(size>=56,'segment bounds')
    raw,va,vs,fo,fs,mp,ip,ns,sflags=struct.unpack_from('<16s8I',data,position+8)
    require(size==56+ns*68 and ns<=256 and fs<=vs<=MAX_IMAGE and va+vs<=0x100000000 and extent(origin+fo,fs,len(data)),'segment extent')
    require(ip&~mp==0 and mp&~7==0,'segment protections')
    segment=Segment(name16(raw),va,vs,fo,fs,mp,ip,position-origin);self.segments.append(segment)
    for i in range(ns):
     at=position+56+i*68;nm,sg,a,z,o,align,rel,nrel,fl,r1,r2=struct.unpack_from('<16s16s9I',data,at)
     section=Section(name16(nm),name16(sg),a,z,o,fl,at-origin)
     require(section.segment==segment.name and va<=a and z<=va+vs-a and align<=31,'section virtual bounds')
     if not section.zero:require(fo<=o and z<=fo+fs-o and a-va==o-fo,'section file/VA bounds')
     self.sections.append(section)
   elif command==2:
    require(size==24 and symtab is None,'symbol command');symtab=struct.unpack_from('<4I',data,position+8)
   elif command==11:
    require(size==80 and self.dysymtab is None,'relocation command');self.dysymtab=struct.unpack_from('<18I',data,position+8)
   position+=size
  require(position==end and self.segments,'load command extent')
  for i,a in enumerate(self.segments):
   for b in self.segments[:i]:
    require(a.address+a.size<=b.address or b.address+b.size<=a.address,'overlapping segment VAs')
    if a.filesize and b.filesize:require(a.fileoff+a.filesize<=b.fileoff or b.fileoff+b.filesize<=a.fileoff,'overlapping segment files')
  for i,a in enumerate(self.sections):
   for b in self.sections[:i]:require(a.address+a.size<=b.address or b.address+b.size<=a.address,'overlapping sections')
  if symtab:
   so,n,st,ss=symtab
   require(n<=1000000 and ss<=MAX_IMAGE and extent(origin+so,n*12,len(data)) and extent(origin+st,ss,len(data)),'symbol table bounds')
   for i in range(n):
    index,t,s,desc,value=struct.unpack_from('<IBBHI',data,origin+so+i*12)
    if t&0xe0 or t&0xe!=0xe or not value:continue
    require(0<s<=len(self.sections) and index<ss,'symbol bounds')
    nul=data.find(b'\0',origin+st+index,origin+st+ss)
    require(nul>=0 and nul-(origin+st+index)<=2048,'symbol string bounds')
    nm=data[origin+st+index:nul].decode('latin1');section=self.sections[s-1]
    # Boundary/debug symbols need not designate usable storage or instructions.
    if not section.address<=value&~1<section.address+section.size:continue
    executable=any(seg.initprot&4 and seg.address<=value&~1<seg.address+seg.size for seg in self.segments)
    require(not(desc&8) or executable or section.kind=='code','Thumb symbol in nonexecutable data')
    address=value|int(bool(desc&8));symbol=Symbol(nm,address,'code' if desc&8 else section.kind)
    if symbol not in self.symbols.setdefault(nm,[]):self.symbols[nm].append(symbol)
 def file_at(self,address,length=4):
  matches=[s for s in self.segments if s.address<=address and length<=s.address+s.filesize-address]
  require(len(matches)==1,'file-backed address bounds')
  s=matches[0];return self.origin+s.fileoff+address-s.address
 def section_at(self,address,length=1):
  matches=[s for s in self.sections if s.address<=address and length<=s.address+s.size-address]
  require(len(matches)==1,'section address bounds');return matches[0]
 def resolve(self,names,kind):
  matches=[]
  for name in names:
   values=self.symbols.get(name,[])
   require(len(values)<=1,'duplicate/ambiguous symbol '+name)
   matches.extend(values)
  unique={(s.address,s.kind) for s in matches}
  require(len(unique)==1,'missing/ambiguous symbol '+','.join(names))
  symbol=matches[0];require(symbol.kind==kind,'symbol kind mismatch '+symbol.name)
  require(kind=='code' or symbol.address%4==0,'data symbol alignment')
  require(kind!='code' or symbol.address&1 or symbol.address%4==0,'ARM function alignment')
  if kind=='code':self.file_at(symbol.address&~1,1)
  else:self.section_at(symbol.address,4)
  return symbol
@dataclass(frozen=True)
class Relocation:
 offset:int;target:int;info:int;owner:str;kernel_names:tuple;kind:str;binding_name:str
@dataclass(frozen=True)
class Inventory:
 name:str;base:int;size:int;carrier_offset:int;kmod_offset:int;hook_offset:int;hook_count:int
 relocations:tuple;segments:tuple;sections:tuple;import_count:int;active_hooks:int

def load_policy():
 raw=read_bounded(Path(__file__).with_name('approved-manifest.json'),1024*1024)
 require(len(raw)<=1024*1024 and hashlib.sha256(raw).hexdigest()==POLICY_SHA256,'packaged policy identity')
 return json.loads(raw)

def inspect_donor(donor,policy):
 require(type(policy) is dict and policy.get('schema')==1,'policy schema')
 identity(donor,policy.get('donor_sha256'),policy.get('donor_size'))
 modules=policy.get('modules');require(type(modules) is list and len(modules)==2,'module policy bounds')
 require({m.get('name') for m in modules}=={'Sandbox','AppleMatch'},'module policy names')
 result=[];old_ranges=[]
 for p in modules:
  origin,base,size=p['carrier_offset'],p['base'],p['size']
  require(type(base) is int and base%4096==0 and 0<size<=16*1024*1024 and size%4096==0,'module bounds')
  require(extent(origin,size,len(donor)),'carrier bounds');mach=Mach(donor,origin)
  require(min(s.address for s in mach.segments)==base and max(s.address+s.size for s in mach.segments)==base+size,'module memory extent')
  require(any(s.fileoff==0 and s.address==base and s.initprot==5 for s in mach.segments),'module header/text')
  for prior,end in old_ranges:require(base+size<=prior or end<=base,'overlapping donor modules')
  old_ranges.append((base,base+size))
  require(mach.dysymtab is not None,'missing local relocations');ds=mach.dysymtab
  require(ds[14]==ds[15]==0,'external relocations unsupported')
  reloff,count=ds[16:18];require(count<=8192 and extent(origin+reloff,count*8,origin+size),'relocation table bounds')
  expected=p['relocations'];require(type(expected) is list and len(expected)==count,'relocation count mismatch')
  rows=[];seen=set()
  for i,r in enumerate(expected):
   off,info=struct.unpack_from('<II',donor,origin+reloff+i*8)
   require(info>>24==4 and off%4==0 and off not in seen,'relocation form/duplicate')
   seen.add(off);target=word(donor,mach.file_at(base+off))
   require((off,info,target)==(r['offset'],r['info'],r['target']),'exact relocation site/word mismatch')
   require(r['kind'] in ('code','data') and r['owner'] in ('self','kernel','provider','Sandbox','AppleMatch'),'relocation owner/kind')
   names=tuple(r['kernel_names']);require(len(names)<=32 and all(type(n) is str and 0<len(n)<=2048 for n in names),'binding names bounds')
   binding_name=r.get('binding_name','');require(not binding_name or binding_name in names,'selected binding must be a donor alias')
   if r['owner']=='provider':require(PROVIDER.get(target)==(names[0] if len(names)==1 else None,r['kind']),'unapproved provider substitution')
   if r['owner']=='self':require(base<=target&~1<base+size,'self relocation target')
   section=mach.section_at(base+off,4);require(not section.zero,'relocation in zero-fill')
   rows.append(Relocation(off,target,info,r['owner'],names,r['kind'],binding_name))
  imports=0;initializers=[]
  for section in mach.sections:
   if section.name=='__nl_symbol_ptr' or section.flags&255 in (6,7,9,10):
    require(section.size%4==0,'pointer section size')
    offsets=range(section.address-base,section.address-base+section.size,4)
    require(all(off in seen for off in offsets),'uncovered import/initializer pointer')
    if section.name=='__nl_symbol_ptr':imports+=section.size//4
  ho,hc=p.get('hook_offset',0),p.get('hook_count',0);require(0<=hc<=512 and extent(ho,hc*4,size),'hook table bounds')
  active=0
  for i in range(hc):
   value=word(donor,mach.file_at(base+ho+i*4))
   if value:
    require(ho+i*4 in seen and mach.section_at(value&~1).kind=='code','uncovered/invalid hook')
    active+=1
  km=p['kmod_offset'];require(extent(km,168,size),'kmod bounds')
  require(word(donor,mach.file_at(base+km+148))==base and word(donor,mach.file_at(base+km+152))==size,'kmod image range')
  require(all(km+off in seen for off in (160,164)),'uncovered kmod entry pointer')
  for off in (160,164):require(mach.section_at(word(donor,mach.file_at(base+km+off))&~1).kind=='code','kmod entry outside code')
  result.append(Inventory(p['name'],base,size,origin,km,ho,hc,tuple(rows),tuple(mach.segments),tuple(mach.sections),imports,active))
 return tuple(result)
@dataclass(frozen=True)
class Binding:
 name:str;address:int;kind:str
@dataclass(frozen=True)
class Patch:
 module:str;offset:int;before:int;after:int;owner:str;symbol:str
@dataclass(frozen=True)
class ModuleImage:
 name:str;base:int;data:bytes;segments:tuple;start:int;stop:int;kmod:int;initializers:tuple;finalizers:tuple
@dataclass(frozen=True)
class Bundle:
 modules:tuple;patches:tuple;format_patches:tuple;bindings:tuple;kernel_sha256:str;donor_sha256:str;compat_patches:tuple=()

def prepare_bundle(donor,kernel,kernel_sha256,bases,policy=None,compatibility=None):
 """Return owned immutable images only after every input/binding validates.

 policy is trusted authority configuration. The supplied kernel digest must be
 approved independently; merely hashing an untrusted kernel is not approval.
 """
 if policy is None:policy=load_policy()
 inventory=inspect_donor(donor,policy);identity(kernel,kernel_sha256);kmach=Mach(kernel)
 require(compatibility in (None,"armv7-no-kernel-neon-v1"),"unknown module compatibility transform")
 if compatibility:require(policy["donor_sha256"]=="ec4787ac012567f9c10ba2d5ab611058545bce7e17cd95ef310eba94bfca9b78","compatibility requires exact original donor")
 require(type(bases) is dict and set(bases)=={m.name for m in inventory},'load base names')
 ranges=[]
 for m in inventory:
  new=bases[m.name];require(type(new) is int and new>=0x80000000 and new%4096==0 and new+m.size<=0x100000000,'load base range/alignment')
  for lo,hi in ranges:require(new+m.size<=lo or hi<=new,'overlapping load bases')
  for seg in kmach.segments:require(new+m.size<=seg.address or seg.address+seg.size<=new,'load base collides with kernel')
  ranges.append((new,new+m.size))
 # Provider absence is a hard dependency error before any image is produced.
 provider={target:kmach.resolve((name,),kind) for target,(name,kind) in PROVIDER.items()}
 bindings={};patches=[];format_patches=[];images=[];compat_patches=[]
 for m in inventory:
  new=bases[m.name];image=bytearray(m.size);delta=new-m.base;mach=Mach(donor,m.carrier_offset)
  for seg in m.segments:
   start=seg.address-m.base;image[start:start+seg.filesize]=donor[m.carrier_offset+seg.fileoff:m.carrier_offset+seg.fileoff+seg.filesize]
  for section in m.sections:
   if section.zero:image[section.address-m.base:section.address-m.base+section.size]=bytes(section.size)
  for r in m.relocations:
   symbol=''
   if r.owner=='self':target=r.target+delta
   elif r.owner in bases:
    other=next(q for q in inventory if q.name==r.owner)
    require(other.base<=r.target&~1<other.base+other.size,'cross-module target range')
    target=r.target+bases[r.owner]-other.base
   else:
    resolved=provider[r.target] if r.owner=='provider' else kmach.resolve((r.binding_name,) if r.binding_name else r.kernel_names,r.kind)
    target=resolved.address;symbol=resolved.name;bindings[symbol]=Binding(symbol,target,resolved.kind)
   require(0<=target<=0xffffffff,'relocation overflow');struct.pack_into('<I',image,r.offset,target)
   patches.append(Patch(m.name,r.offset,r.target,target,r.owner,symbol))
  # These fields are format-defined VA metadata, not guessed pointer scanning.
  for seg in m.segments:
   struct.pack_into('<I',image,seg.header+24,seg.address+delta)
   format_patches.append(Patch(m.name,seg.header+24,seg.address,seg.address+delta,'format','segment.vmaddr:'+seg.name))
  for section in m.sections:
   struct.pack_into('<I',image,section.header+32,section.address+delta)
   format_patches.append(Patch(m.name,section.header+32,section.address,section.address+delta,'format','section.addr:'+section.name))
  struct.pack_into('<I',image,m.kmod_offset+148,new)
  format_patches.append(Patch(m.name,m.kmod_offset+148,m.base,new,'format','kmod_info.address'))
  if compatibility and m.name=='Sandbox':
   require(m.size==45056 and 28+word(image,20)<=0x1000,'scalar shim header extent')
   require(any(seg.initprot==5 and seg.maxprot==5 and seg.address-m.base<=0x1000 and 0x100c<=seg.address-m.base+seg.filesize for seg in m.segments),'scalar shim executable range')
   require(all(sec.address-m.base+sec.size<=0x1000 or sec.address-m.base>=0x100c for sec in m.sections),'scalar shim section overlap')
   require(all(not(0x1000<=r.offset<0x100c) for r in m.relocations),'scalar shim relocation overlap')
   from scalar_compat import transform
   try:ported,changes=transform(bytes(image))
   except ValueError as e:raise ValidationError(str(e)) from e
   image=bytearray(ported)
   compat_patches.extend(Patch(m.name,offset,before,after,'compatibility',compatibility) for offset,before,after in changes)
  starts=[];stops=[]
  for s in m.sections:
   if s.flags&255 in (9,10):
    values=[word(image,s.address-m.base+i) for i in range(0,s.size,4)]
    require(all(any(seg.initprot&4 and seg.address+delta<=v&~1<seg.address+delta+seg.size for seg in m.segments) for v in values),'initializer outside executable segment')
    (starts if s.flags&255==9 else stops).extend(values)
  segments=tuple(Segment(s.name,s.address+delta,s.size,s.fileoff,s.filesize,s.maxprot,s.initprot,s.header) for s in m.segments)
  images.append(ModuleImage(m.name,new,bytes(image),segments,word(image,m.kmod_offset+160),word(image,m.kmod_offset+164),new+m.kmod_offset,tuple(starts),tuple(stops)))
 return Bundle(tuple(images),tuple(patches),tuple(format_patches),tuple(sorted(bindings.values(),key=lambda b:b.name)),kernel_sha256,policy['donor_sha256'],tuple(compat_patches))

def verify_link_bindings(bundle,final_kernel,approved_sha256):
 """Second link pass: every referenced symbol must retain its exact address.
 No native start is permitted merely because this offline comparison succeeds.
 """
 identity(final_kernel,approved_sha256);mach=Mach(final_kernel)
 for module in bundle.modules:
  for segment in mach.segments:require(module.base+len(module.data)<=segment.address or segment.address+segment.size<=module.base,'final kernel collides with relocated pages')
 for b in bundle.bindings:require(mach.resolve((b.name,),b.kind).address==b.address,'final link binding changed '+b.name)
 return True

def report(bundle):
 return dict(schema=1,donor_sha256=bundle.donor_sha256,kernel_sha256=bundle.kernel_sha256,
  native_execution=False,abi_105_hooks_certified=False,start_order=['AppleMatch','Sandbox'],
  modules=[dict(name=m.name,base=m.base,size=len(m.data),sha256=hashlib.sha256(m.data).hexdigest(),kmod=m.kmod,start=m.start,stop=m.stop,initializers=m.initializers,finalizers=m.finalizers,segments=[dict(name=s.name,address=s.address,size=s.size,maxprot=s.maxprot,initprot=s.initprot) for s in m.segments]) for m in bundle.modules],
  compatibility_patches=[vars(p) for p in bundle.compat_patches],relocations=[vars(p) for p in bundle.patches],format_patches=[vars(p) for p in bundle.format_patches],bindings=[vars(b) for b in bundle.bindings],
  runtime_requirements=['exact allocated bases and final linked symbol addresses','source provider real policy/credential lifecycle and published matching service','copy then enforce segment protections and synchronize instruction cache','genuine C++ initializers/kmod start in original lifecycle order','retain all module pages and metadata while hooks, profiles or extensions exist','isolated native deny/allow/profile/extension tests; all105 hook ABI review'])

def render_c(bundle):
 """C embedding for an isolated native experiment, with a real link-address guard.

 The caller must separately validate this embedding against final symbols using
 verify_link_bindings. It contains no allocator, start call or registration path.
 """
 require(sum(len(m.data) for m in bundle.modules)<=256*1024 and len(bundle.bindings)<=512,'embedding bounds')
 lines=['/* Generated from exact approved donor; no native execution authorized. */',
  '#include <stdint.h>','#include <stddef.h>',
  'struct leo_sb_segment { uint32_t address,size,maxprot,initprot; };',
  'struct leo_sb_module { const char *name; const uint8_t *bytes; uint32_t size,base,kmod,start,stop; const struct leo_sb_segment *segments; uint32_t segment_count; const uint32_t *initializers; uint32_t initializer_count; const uint32_t *finalizers; uint32_t finalizer_count; };',
  'struct leo_sb_binding { const unsigned char *linked; uint32_t expected; };']
 for i,m in enumerate(bundle.modules):
  lines.append('static const uint8_t leo_sb_bytes_%u[] = {'%i)
  for off in range(0,len(m.data),32):lines.append(','.join('0x%02x'%v for v in m.data[off:off+32])+',')
  lines.append('};')
  lines.append('static const struct leo_sb_segment leo_sb_segments_%u[] = {'%i)
  lines.extend('{0x%xU,0x%xU,%uU,%uU},'%(g.address,g.size,g.maxprot,g.initprot) for g in m.segments);lines.append('};')
  for title,values in (('init',m.initializers),('fini',m.finalizers)):
   lines.append('static const uint32_t leo_sb_%s_%u[] = {%s};'%(title,i,','.join('0x%xU'%v for v in values) if values else '0'))
 lines.append('const struct leo_sb_module leo_sb_generated_modules[] = {')
 for i,m in enumerate(bundle.modules):
  lines.append('{%s,leo_sb_bytes_%u,%uU,0x%xU,0x%xU,0x%xU,0x%xU,leo_sb_segments_%u,%uU,leo_sb_init_%u,%uU,leo_sb_fini_%u,%uU},'%(json.dumps(m.name),i,len(m.data),m.base,m.kmod,m.start,m.stop,i,len(m.segments),i,len(m.initializers),i,len(m.finalizers)))
 lines.extend(['};','const uint32_t leo_sb_generated_module_count = %uU;'%len(bundle.modules),
  'const uint32_t leo_sb_generated_start_order[] = {%s};'%','.join(str(next(i for i,m in enumerate(bundle.modules) if m.name==name))+'U' for name in ('AppleMatch','Sandbox'))])
 for i,b in enumerate(bundle.bindings):
  require(re.fullmatch(r'[A-Za-z_.$][A-Za-z0-9_.$]*',b.name) is not None,'C binding symbol encoding')
  lines.append('extern const unsigned char leo_sb_symbol_%u[] __asm__(%s);'%(i,json.dumps(b.name)))
 lines.append('static const struct leo_sb_binding leo_sb_bindings[] = {')
 lines.extend('{leo_sb_symbol_%u,0x%xU},'%(i,b.address) for i,b in enumerate(bundle.bindings));lines.append('};')
 lines.extend(['int leo_sb_generated_bindings_match(void) {',
  ' for (size_t i=0;i<sizeof(leo_sb_bindings)/sizeof(leo_sb_bindings[0]);++i)',
  '  if ((uintptr_t)leo_sb_bindings[i].linked != leo_sb_bindings[i].expected) return 0;',
  ' return 1;','}',
  'const char leo_sb_generated_donor_sha256[] = '+json.dumps(bundle.donor_sha256)+';',
  'const char leo_sb_generated_first_link_sha256[] = '+json.dumps(bundle.kernel_sha256)+';'])
 return '\n'.join(lines)+'\n'

def main():
 parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--donor',required=True,type=Path);parser.add_argument('--kernel-symbols',required=True,type=Path);parser.add_argument('--approved-kernel-sha256',required=True);parser.add_argument('--sandbox-base',required=True,type=lambda s:int(s,0));parser.add_argument('--applematch-base',required=True,type=lambda s:int(s,0));parser.add_argument('--emit-c',action='store_true',help='print generated C to stdout after complete validation');args=parser.parse_args()
 try:
  bundle=prepare_bundle(read_bounded(args.donor),read_bounded(args.kernel_symbols),args.approved_kernel_sha256,{'Sandbox':args.sandbox_base,'AppleMatch':args.applematch_base})
  print(render_c(bundle) if args.emit_c else json.dumps(report(bundle),indent=2))
 except (ValidationError,OSError) as error:parser.exit(1,'rejected: '+str(error)+'\n')
if __name__=='__main__':main()
