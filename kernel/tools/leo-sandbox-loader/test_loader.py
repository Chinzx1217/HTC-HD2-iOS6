"""Offline relocation behavior. Synthetic symbols never authorize native loading."""
import copy, hashlib, importlib.util, json, os, struct, subprocess, tempfile, unittest
from pathlib import Path
HERE=Path(__file__).resolve().parent
EXPORTS={0x806781c1:('_leo_photos_copy_entitlements_for_proc','code'),0x806785e5:('_leo_photos_copy_signing_identifier_for_cred','code'),0x80677d55:('_leo_photos_get_boolean_for_cred','code'),0x806876c0:('_leo_photos_amfi_metaclass_global','data'),0x80678625:('_leo_photos_copy_seatbelt_profiles','code'),0x80678739:('_leo_photos_free_seatbelt_profiles','code'),0x80678619:('_leo_photos_initialize_manifest_authority','code')}
def segment(name,va,vs,fo,fs,prot,sections=()):
 out=bytearray(struct.pack('<II16s8I',1,56+68*len(sections),name.encode(),va,vs,fo,fs,prot,prot,len(sections),0))
 for nm,a,z,o,flags in sections:out+=struct.pack('<16s16s9I',nm.encode(),name.encode(),a,z,o,2,0,0,flags,0,0)
 return out

def fixture_module(name,base,other,kmod_address_relocation=True):
 size=0x3000;d=bytearray(b'\xa5'*size)
 sections=[('__nl_symbol_ptr',base+0x1000,48,0x1000,0),('__data',base+0x1030,0x2d0,0x1030,0),('__bss',base+0x1e00,32,0,1),('__mod_init_func',base+0x1300,4,0x1300,9)]
 cmds=[segment('__TEXT',base,0x1000,0,0x1000,5,[('__text',base+0x400,0x100,0x400,0x80000400)]),segment('__DATA',base+0x1000,0x1000,0x1000,0x1000,3,sections),segment('__LINKEDIT',base+0x2000,0x1000,0x2000,0x1000,1)]
 rows=[]
 def relocation(off,target,owner,names=(),kind='data'):
  struct.pack_into('<I',d,off,target);rows.append(dict(offset=off,target=target,info=0x4000001,owner=owner,kernel_names=list(names),kind=kind))
 relocation(0x1000,base+0x401,'self',kind='code');relocation(0x1004,0x80000401,'kernel',['_kernel_function'],'code');relocation(0x1008,0x80001000,'kernel',['_kernel_data'])
 relocation(0x100c,other+0x401,'AppleMatch' if name=='Sandbox' else 'Sandbox',kind='code')
 for i,(target,(symbol,kind)) in enumerate(EXPORTS.items()):relocation(0x1010+i*4,target,'provider',[symbol],kind)
 relocation(0x102c,base+0x1e00,'self')
 for off,target in ((0x1194,base),(0x11a0,base+0x401),(0x11a4,base+0x405),(0x1200,base+0x401),(0x1208,base+0x405),(0x1300,base+0x409)):
  if off==0x1194 and not kmod_address_relocation:struct.pack_into('<I',d,off,target)
  else:relocation(off,target,'self',kind='code' if target&1 else 'data')
 struct.pack_into('<I',d,0x1198,size);d[0x110c:0x110c+len(name)+1]=name.encode()+b'\0';d[0x114c:0x1150]=b'1.0\0';struct.pack_into('<II',d,0x1204,0,base+0x405);struct.pack_into('<I',d,0x120c,0)
 ds=[0]*18;ds[16:18]=[0x2000,len(rows)];cmds.append(struct.pack('<II18I',11,80,*ds))
 struct.pack_into('<7I',d,0,0xfeedface,12,9,11,len(cmds),sum(map(len,cmds)),0);d[28:28+sum(map(len,cmds))]=b''.join(cmds)
 for i,row in enumerate(rows):struct.pack_into('<II',d,0x2000+i*8,row['offset'],row['info'])
 return bytes(d),dict(name=name,carrier_offset=0,base=base,size=size,kmod_offset=0x1100,hook_offset=0x1200,hook_count=4,relocations=rows)

def fixture_policy(kmod_address_relocation=True):
 a,am=fixture_module('Sandbox',0x8068f000,0x8068b000,kmod_address_relocation);b,bm=fixture_module('AppleMatch',0x8068b000,0x8068f000,kmod_address_relocation);bm['carrier_offset']=len(a);donor=a+b
 return donor,dict(schema=1,donor_sha256=hashlib.sha256(donor).hexdigest(),donor_size=len(donor),modules=[am,bm])

def fixture_kernel(extra=(),omit=(),wrong=(),duplicate=False):
 symbols=[('_kernel_function','code'),('_kernel_data','data')]+list(EXPORTS.values())+list(extra)
 symbols=[(n,'data' if n in wrong else k) for n,k in dict(symbols).items() if n not in omit]
 if duplicate:symbols.append((symbols[0][0],'code'))
 strings=bytearray(b'\0');entries=bytearray();targets={};code=0x81000400;data=0x81001040
 for name,kind in symbols:
  value=code if kind=='code' else data
  if kind=='code':code+=4
  else:data+=4
  entries+=struct.pack('<IBBHI',len(strings),0xf,1 if kind=='code' else 2,8 if kind=='code' else 0,value)
  targets[name]=value|(1 if kind=='code' else 0);strings+=name.encode()+b'\0'
 linksize=((len(entries)+len(strings)+4095)//4096)*4096
 cmds=[segment('__TEXT',0x81000000,0x1000,0,0x1000,5,[('__text',0x81000400,0x800,0x400,0x80000400)]),segment('__DATA',0x81001000,0x1000,0x1000,0x1000,3,[('__data',0x81001000,0x1000,0x1000,0)]),segment('__LINKEDIT',0x81002000,linksize,0x2000,linksize,1),struct.pack('<6I',2,24,0x2000,len(symbols),0x2000+len(entries),len(strings))]
 d=bytearray(0x2000+linksize);struct.pack_into('<7I',d,0,0xfeedface,12,9,2,len(cmds),sum(map(len,cmds)),0);d[28:28+sum(map(len,cmds))]=b''.join(cmds);d[0x2000:0x2000+len(entries)]=entries;d[0x2000+len(entries):0x2000+len(entries)+len(strings)]=strings
 return bytes(d),targets

class RelocatorTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  path=HERE/'loader.py';cls.loader=None
  if path.exists():
   import sys
   spec=importlib.util.spec_from_file_location('sandbox_loader',path);cls.loader=importlib.util.module_from_spec(spec);sys.modules[spec.name]=cls.loader;spec.loader.exec_module(cls.loader)
 def setUp(self):
  self.donor,self.policy=fixture_policy();self.kernel,self.symbols=fixture_kernel();self.bases={'Sandbox':0x90000000,'AppleMatch':0x90010000}
 def prepare(self,donor=None,kernel=None,policy=None,bases=None,pin=None):
  if self.loader is None:self.fail('exact-site relocation behavior is not implemented')
  kernel=self.kernel if kernel is None else kernel
  return self.loader.prepare_bundle(self.donor if donor is None else donor,kernel,hashlib.sha256(kernel).hexdigest() if pin is None else pin,self.bases if bases is None else bases,self.policy if policy is None else policy)
 def test_relocates_self_cross_kernel_provider_and_preserves_thumb(self):
  bundle=self.prepare();sb=bundle.modules[0]
  self.assertEqual(len(bundle.patches),36)
  for offset,want in ((0x1000,0x90000401),(0x1004,0x81000401),(0x1008,0x81001040),(0x100c,0x90010401),(0x1010,0x81000405),(0x101c,0x81001044),(0x102c,0x90001e00)):
   self.assertEqual(struct.unpack_from('<I',sb.data,offset)[0],want)
  self.assertEqual((sb.start,sb.stop,sb.initializers),(0x90000401,0x90000405,(0x90000409,)))
  self.assertIsInstance(sb.data,bytes)
  with self.assertRaises((AttributeError,TypeError)):sb.data=b''
 def test_zero_fill_and_explicit_header_addresses_are_rebased(self):
  sb=self.prepare().modules[0]
  self.assertEqual(sb.data[0x1e00:0x1e20],b'\0'*32)
  self.assertEqual(struct.unpack_from('<I',sb.data,28+24)[0],0x90000000)
  self.assertEqual(struct.unpack_from('<I',sb.data,28+56+32)[0],0x90000400)
  self.assertEqual(tuple(s.initprot for s in sb.segments),(5,3,1))
 def test_kmod_load_address_rebases_when_original_has_no_local_record(self):
  donor,policy=fixture_policy(False)
  try:bundle=self.prepare(donor=donor,policy=policy)
  except self.loader.ValidationError as error:self.fail(str(error))
  self.assertEqual(len(bundle.patches),34)
  self.assertEqual(struct.unpack_from('<I',bundle.modules[0].data,0x1194)[0],0x90000000)
 def test_thumb_symbols_in_executable_initcode_without_section_instruction_flag(self):
  # The original donor initcode section has flags0 but real Thumb n_desc.
  kernel=bytearray(self.kernel);struct.pack_into('<I',kernel,28+56+56,0)
  self.assertEqual(struct.unpack_from('<I',self.prepare(kernel=bytes(kernel)).modules[0].data,0x1004)[0],0x81000401)
 def test_native_start_order_initializes_applematch_before_sandbox(self):
  bundle=self.prepare();report=self.loader.report(bundle)
  self.assertIn('start_order',report,'native dependency order is missing')
  self.assertEqual(report['start_order'],['AppleMatch','Sandbox'])
 def test_second_link_pass_rejects_a_changed_binding_even_with_new_approved_digest(self):
  bundle=self.prepare()
  self.assertTrue(self.loader.verify_link_bindings(bundle,self.kernel,hashlib.sha256(self.kernel).hexdigest()))
  changed=bytearray(self.kernel);struct.pack_into('<I',changed,0x2000+8,0x81000b00)
  with self.assertRaisesRegex(self.loader.ValidationError,'final link binding changed'):
   self.loader.verify_link_bindings(bundle,bytes(changed),hashlib.sha256(changed).hexdigest())
 def test_second_link_pass_rejects_new_kernel_mapping_over_relocated_pages(self):
  bundle=self.prepare();changed=bytearray(self.kernel)
  struct.pack_into('<I',changed,28+124+124+24,0x90000000)
  with self.assertRaisesRegex(self.loader.ValidationError,'collid'):
   self.loader.verify_link_bindings(bundle,bytes(changed),hashlib.sha256(changed).hexdigest())
 def test_c_embedding_has_real_linked_address_guard_and_arm_segment_descriptors(self):
  bundle=self.prepare()
  if not hasattr(self.loader,'render_c'):self.fail('native embedding and binding guard are not implemented')
  source=self.loader.render_c(bundle)
  with tempfile.TemporaryDirectory() as directory:
   p=Path(directory);(p/'embedding.c').write_text(source)
   result=subprocess.run(['clang','-target','armv7-none-eabi','-ffreestanding','-std=c11','-Wall','-Wextra','-Werror','-c',str(p/'embedding.c'),'-o',str(p/'embedding.o')],capture_output=True,text=True)
   self.assertEqual(result.returncode,0,result.stdout+result.stderr)
   self.assertGreater((p/'embedding.o').stat().st_size,0x6000)
   definitions='\n'.join('const unsigned char actual_%u[4] __asm__(%s) = {0};'%(i,json.dumps(b.name)) for i,b in enumerate(bundle.bindings))
   (p/'driver.c').write_text(source+'\n'+definitions+'\nint main(void) { if (leo_sb_generated_bindings_match()) return 1; return leo_sb_generated_module_count==2 && leo_sb_generated_start_order[0]==1 && leo_sb_generated_start_order[1]==0 && leo_sb_generated_modules[0].segments[0].initprot==5 && leo_sb_generated_modules[0].segments[1].initprot==3 ? 0:2; }\n')
   result=subprocess.run(['clang','-std=c11','-Wall','-Wextra','-Werror',str(p/'driver.c'),'-o',str(p/'driver')],capture_output=True,text=True)
   self.assertEqual(result.returncode,0,result.stdout+result.stderr)
   self.assertEqual(subprocess.run([str(p/'driver')]).returncode,0)
  self.assertEqual([(p.owner,p.offset,p.before,p.after) for p in bundle.format_patches if p.symbol=='kmod_info.address'],[('format',0x1194,0x8068f000,0x90000000),('format',0x1194,0x8068b000,0x90010000)])
 def test_kernel_zero_fill_globals_bind_virtual_storage_without_file_bytes(self):
  kernel=bytearray(self.kernel)
  struct.pack_into('<I',kernel,28+124+36,0)
  struct.pack_into('<I',kernel,28+124+56+56,1)
  try:bundle=self.prepare(kernel=bytes(kernel))
  except self.loader.ValidationError as error:self.fail(str(error))
  self.assertEqual(struct.unpack_from('<I',bundle.modules[0].data,0x1008)[0],0x81001040)
 def test_explicit_donor_alias_selection_requires_a_real_named_member(self):
  policy=copy.deepcopy(self.policy)
  policy['modules'][0]['relocations'][1]['kernel_names']=['_memcpy','_memmove']
  policy['modules'][0]['relocations'][1]['binding_name']='_memmove'
  kernel,targets=fixture_kernel(extra=[('_memcpy','code'),('_memmove','code')])
  try:bundle=self.prepare(kernel=kernel,policy=policy)
  except self.loader.ValidationError as error:self.fail(str(error))
  self.assertEqual(struct.unpack_from('<I',bundle.modules[0].data,0x1004)[0],targets['_memmove'])
  policy['modules'][0]['relocations'][1]['binding_name']='_unrelated'
  with self.assertRaises(self.loader.ValidationError):self.prepare(kernel=kernel,policy=policy)
 def test_changed_donor_and_wrong_kernel_pin_reject_without_partial_output(self):
  self.prepare()
  bad=bytearray(self.donor);bad[0x1004]^=1
  for kwargs in ({'donor':bytes(bad)},{'pin':'00'*32}):
   with self.assertRaisesRegex(self.loader.ValidationError,'identity'):self.prepare(**kwargs)
 def test_missing_provider_or_wrong_metaclass_symbol_kind_reject(self):
  for kwargs in ({'omit':['_leo_photos_initialize_manifest_authority']},{'wrong':['_leo_photos_copy_entitlements_for_proc']}):
   kernel,_=fixture_kernel(**kwargs)
   with self.assertRaisesRegex(self.loader.ValidationError,'symbol|kind'):self.prepare(kernel=kernel)
  kernel,_=fixture_kernel(duplicate=True)
  with self.assertRaisesRegex(self.loader.ValidationError,'duplicate'):self.prepare(kernel=kernel)
 def test_changed_missing_duplicate_and_uncovered_hook_relocations_reject(self):
  for change in ('missing','duplicate','target','coverage','format'):
   policy=copy.deepcopy(self.policy);rows=policy['modules'][0]['relocations']
   if change=='missing':rows.pop()
   if change=='duplicate':rows.append(rows[0])
   if change=='target':rows[0]['target']^=4
   if change=='coverage':policy['modules'][0]['hook_count']=5
   if change=='format':rows[0]['info']|=0x1000000
   with self.subTest(change=change),self.assertRaises(self.loader.ValidationError):self.prepare(policy=policy)
 def test_bad_module_mappings_reject_overlap_overflow_and_kernel_collision(self):
  for bases in ({'Sandbox':0x90000001,'AppleMatch':0x90010000},{'Sandbox':0x90000000,'AppleMatch':0x90001000},{'Sandbox':0xfffff000,'AppleMatch':0x90010000},{'Sandbox':0x81000000,'AppleMatch':0x90010000},{'Sandbox':0x90000000}):
   with self.subTest(bases=bases),self.assertRaises(self.loader.ValidationError):self.prepare(bases=bases)
 def test_malformed_kernel_extents_fail_with_typed_error(self):
  for length in (0,27,28,40,len(self.kernel)-1):
   kernel=self.kernel[:length]
   with self.subTest(length=length),self.assertRaises(self.loader.ValidationError):self.prepare(kernel=kernel)
  kernel=bytearray(self.kernel);struct.pack_into('<I',kernel,32,0xfffffffc)
  with self.assertRaises(self.loader.ValidationError):self.prepare(kernel=bytes(kernel))

class OriginalDonorTests(unittest.TestCase):
 @unittest.skipUnless(os.environ.get('LEO_SANDBOX_DONOR'),'set preserved donor/current symbols')
 def test_original_exact_474_sites_and_current_kernel_missing_provider_reject(self):
  import sys
  sys.path.insert(0,str(HERE));import loader
  donor=Path(os.environ['LEO_SANDBOX_DONOR']).read_bytes();policy=loader.load_policy();inventory=loader.inspect_donor(donor,policy)
  self.assertEqual([(m.name,len(m.relocations),m.import_count,m.active_hooks) for m in inventory],[('Sandbox',465,154,105),('AppleMatch',9,5,0)])
  # Positive relocation uses an explicitly synthetic symbol-only kernel. It
  # cannot load a provider, register a policy, or prove any kernel ABI contract.
  names={r.get('binding_name',r['kernel_names'][0]):r['kind'] for m in policy['modules'] for r in m['relocations'] if r['owner']=='kernel'}
  synthetic,targets=fixture_kernel(extra=names.items());bases={'Sandbox':0x90000000,'AppleMatch':0x90010000}
  bundle=loader.prepare_bundle(donor,synthetic,hashlib.sha256(synthetic).hexdigest(),bases,policy)
  self.assertEqual(len(bundle.patches),474)
  byname={m.name:m for m in bundle.modules}
  self.assertEqual(byname['Sandbox'].start,0x900075e9)
  self.assertEqual(byname['AppleMatch'].start,0x90011f2d)
  for model in inventory:
   output=byname[model.name];allowed=set()
   for patch in bundle.patches+bundle.format_patches:
    if patch.module==model.name:allowed.update(range(patch.offset,patch.offset+4))
   for section in model.sections:
    if section.zero:allowed.update(range(section.address-model.base,section.address-model.base+section.size))
   for i,actual in enumerate(output.data):
    if i not in allowed:self.assertEqual(actual,donor[model.carrier_offset+i],f'unlisted byte patch {model.name}+{i:x}')
   for row in model.relocations:
    actual=struct.unpack_from('<I',output.data,row.offset)[0]
    if row.owner=='kernel':self.assertEqual(actual,targets[row.binding_name or row.kernel_names[0]])
   for i in range(model.hook_count):
    old=struct.unpack_from('<I',donor,model.carrier_offset+model.hook_offset+i*4)[0]
    actual=struct.unpack_from('<I',output.data,model.hook_offset+i*4)[0]
    self.assertEqual(actual,old-model.base+bases[model.name] if old else 0)
  for offset,name in ((0x9284,'_sysctl__security_mac_children'),(0x92d0,'_sysctl_handle_string'),(0x9300,'_sysctl_handle_int')):
   self.assertEqual(struct.unpack_from('<I',byname['Sandbox'].data,offset)[0],targets[name])
  kernel=Path(os.environ['LEO_SANDBOX_KERNEL']).read_bytes()
  with self.assertRaisesRegex(loader.ValidationError,'_leo_photos_'):
   loader.prepare_bundle(donor,kernel,hashlib.sha256(kernel).hexdigest(),{'Sandbox':0x90000000,'AppleMatch':0x90010000},policy)

 @unittest.skipUnless(os.environ.get('LEO_SANDBOX_DONOR'),'set preserved donor/current symbols')
 def test_exact_original_scalar_compatibility_is_explicit_and_bounded(self):
  import sys
  sys.path.insert(0,str(HERE));import loader
  donor=Path(os.environ['LEO_SANDBOX_DONOR']).read_bytes();policy=loader.load_policy()
  names={r.get('binding_name',r['kernel_names'][0]):r['kind'] for m in policy['modules'] for r in m['relocations'] if r['owner']=='kernel'}
  kernel,_=fixture_kernel(extra=names.items());sha=hashlib.sha256(kernel).hexdigest();bases={'Sandbox':0x90000000,'AppleMatch':0x90010000}
  original=loader.prepare_bundle(donor,kernel,sha,bases)
  port=loader.prepare_bundle(donor,kernel,sha,bases,compatibility='armv7-no-kernel-neon-v1')
  self.assertEqual(original.compat_patches,());self.assertEqual(len(port.compat_patches),5)
  self.assertEqual(original.modules[1],port.modules[1]);self.assertEqual(original.patches,port.patches);self.assertEqual(original.bindings,port.bindings)
  allowed=set()
  for patch in port.compat_patches:
   self.assertEqual(patch.module,'Sandbox');self.assertEqual(patch.owner,'compatibility')
   self.assertEqual(struct.unpack_from('<I',original.modules[0].data,patch.offset)[0],patch.before)
   self.assertEqual(struct.unpack_from('<I',port.modules[0].data,patch.offset)[0],patch.after)
   allowed.update(range(patch.offset,patch.offset+4))
  self.assertEqual(allowed,set(range(0x1000,0x100c))|set(range(0x6468,0x646c))|set(range(0x6480,0x6484)))
  self.assertTrue(all(a==b for i,(a,b) in enumerate(zip(original.modules[0].data,port.modules[0].data)) if i not in allowed))
  self.assertEqual(len(loader.report(port)['compatibility_patches']),5)
  with self.assertRaises(loader.ValidationError):loader.prepare_bundle(donor,kernel,sha,bases,compatibility='unknown')
  synthetic,synthetic_policy=fixture_policy()
  with self.assertRaisesRegex(loader.ValidationError,'exact original donor'):loader.prepare_bundle(synthetic,kernel,sha,bases,synthetic_policy,compatibility='armv7-no-kernel-neon-v1')
