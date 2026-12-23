"""Actual C observer over the actual pinned SMEM fixture, with hostile reads."""
from pathlib import Path
import hashlib,subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
PLATFORM=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
FIXTURE=ROOT.parents[2]/'private-reference/qemu-hd2-20261018/images/smem.bin'
class NativeTransportTests(unittest.TestCase):
 @classmethod
 def tearDownClass(cls):
  if hasattr(cls,'temp'): cls.temp.cleanup()
 def executable(self):
  source=PLATFORM/'leo_audio_native_transport.c'
  self.assertTrue(source.exists(),'Read-only native observer is not implemented')
  cls=type(self)
  if not hasattr(cls,'binary'):
   self.assertEqual(hashlib.sha256(FIXTURE.read_bytes()).hexdigest(),'abe1d01486ff53292929e5a8bd047466cd4d87d7ea70a1a64dd8b0365112f160')
   cls.temp=tempfile.TemporaryDirectory(prefix='leo-audio-native-')
   cls.binary=Path(cls.temp.name)/'observer'
   subprocess.run(['clang','-std=c99','-Wall','-Wextra','-Werror','-pedantic','-fsanitize=address,undefined','-I',str(PLATFORM),str(source),str(PLATFORM/'leo_audio_smem.c'),str(Path(__file__).with_name('native_transport_fixture.c')),'-o',str(cls.binary)],check=True)
  return cls.binary
 def run_case(self,name):
  r=subprocess.run([str(self.executable()),name,str(FIXTURE)],capture_output=True,text=True,timeout=15)
  self.assertEqual(r.returncode,0,r.stdout+r.stderr)
  self.assertIn(name+' OK',r.stdout)
 def test_armv7_freestanding_compile(self):
  self.executable()
  obj=Path(type(self).temp.name)/'observer.armv7.o'
  subprocess.run(['clang','-target','armv7-none-eabi','-ffreestanding','-std=c99','-Wall','-Wextra','-Werror','-pedantic','-c',str(PLATFORM/'leo_audio_native_transport.c'),'-o',str(obj)],check=True)
  self.assertGreater(obj.stat().st_size,0)
for name in ('capture','indices_move','unstable','reset_marker','owner_notice','copy_failure','layout_changed','channel_close','smsm_layout','smsm_bounds','smsm_overlap','missing_channel','invalid_arguments','explicit_invalidation','mapping_owner_changed','invalid_owner_span_latches','null_callbacks_clear_output','copy_fence_order','unsafe_alias_no_clear','pointer_wrap_no_access','unobserved_reset_limit'):
 def test(self,n=name): self.run_case(n)
 setattr(NativeTransportTests,'test_'+name,test)
if __name__=='__main__':unittest.main(verbosity=2)
