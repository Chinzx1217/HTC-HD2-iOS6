"""Tests actual SMD stream I/O C core; only register adapter is host RAM."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest
PLATFORM=Path(__file__).resolve().parents[2]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class SMDTests(unittest.TestCase):
    @classmethod
    def tearDownClass(cls):
        if hasattr(cls,'tmp'): cls.tmp.cleanup()
    def run_case(self,name):
        source=Path(os.environ.get('LEO_SMD_SOURCE',str(PLATFORM/'leo_audio_smd.c')))
        self.assertTrue(source.exists(),'SMD atomic ring transport core is not implemented')
        cls=type(self)
        if not hasattr(cls,'exe'):
            cls.tmp=tempfile.TemporaryDirectory(prefix='hd2-smd-')
            cls.exe=Path(cls.tmp.name)/'smd-tests'
            subprocess.run(['clang','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(PLATFORM),str(source),str(PLATFORM/'leo_audio_dal.c'),str(Path(__file__).with_name('smd_fixture.c')),'-o',str(cls.exe)],check=True)
        r=subprocess.run([str(cls.exe),name],capture_output=True,text=True)
        self.assertEqual(r.returncode,0,r.stdout+r.stderr)
        self.assertIn(name+' OK',r.stdout)
for name in ('wrapped_tx','backpressure','wrapped_rx','wrapped_header_rx','dal_roundtrip','partial_rx','coalesced_rx','invalid_head_tail','peer_reset_tx','peer_reset_rx','bad_frame','closed_channel','bind_bounds'):
    def test(self,n=name): self.run_case(n)
    setattr(SMDTests,'test_'+name,test)
if __name__=='__main__':unittest.main()
