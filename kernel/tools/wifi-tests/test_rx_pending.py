"""W1C burst/liveness tests on real production C, not physical evidence."""
from pathlib import Path
import subprocess
import tempfile
import unittest
HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1] / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class RxPendingTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.temp=tempfile.TemporaryDirectory(prefix='hd2-wifi-rx-pending-')
  cls.addClassCleanup(cls.temp.cleanup)
  cls.binary=Path(cls.temp.name)/'rx'
  subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Darm=1',
    '-fsanitize=address,undefined','-I'+str(SRC),str(HERE/'rx_pending_fixture.c'),
    str(SRC/'leo_wifi_sdio.c'),str(SRC/'leo_wifi_download.c'),'-o',str(cls.binary)],check=True)
 def case(self,name):
  result=subprocess.run([str(self.binary),name],capture_output=True,text=True,timeout=25)
  self.assertEqual(result.returncode,0,result.stdout+result.stderr)
 def test_cdc_response_behind_data_survives_single_acknowledged_indication(self):self.case('cdc')
 def test_drain_survives_slice_limit_and_zero_header_stops_f2_reads(self):self.case('slices')
 def test_idle_without_indication_does_not_read_f2(self):self.case('idle')
 def test_endpoint_rejects_truncated_tail_at_exact_fifo_end(self):
  result=subprocess.run([str(self.binary),'truncated'],capture_output=True,text=True,timeout=25)
  self.assertNotEqual(result.returncode,0,'Endpoint fabricated the missing frame tail')
  self.assertIn('F2_TRUNCATED_FRAME',result.stderr)

if __name__=='__main__':unittest.main()
