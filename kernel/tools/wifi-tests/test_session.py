"""Actual production MMIO runtime, ASan/UBSan, synthetic hardware only."""
from pathlib import Path
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class LiveSessionTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.temp = tempfile.TemporaryDirectory(prefix='hd2-wifi-runtime-')
  cls.addClassCleanup(cls.temp.cleanup)
  cls.binary = Path(cls.temp.name) / 'runtime'
  subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Darm=1','-fsanitize=address,undefined','-I'+str(SRC),str(Path(__file__).with_name('session_fixture.c')),str(SRC/'leo_wifi_sdio.c'),str(SRC/'leo_wifi_download.c'),'-o',str(cls.binary)],check=True)
 def case(self,name):
  r=subprocess.run([str(self.binary),name],capture_output=True,text=True,timeout=20)
  self.assertEqual(r.returncode,0,r.stdout+r.stderr)
 def test_open_owns_live_hardware_until_explicit_close(self):self.case('lifecycle')
 def test_output_enqueue_is_bounded_nonblocking_then_real_bdc_transmit(self):self.case('queue')
 def test_real_bdc_receive_preserves_packet_on_short_capacity(self):self.case('receive')
 def test_real_cdc_set_and_get_roundtrip_on_owned_session(self):self.case('cdc')
 def test_disable_quiesces_queues_without_hardware_io(self):self.case('disable')
 def test_f2_failure_poisons_session_until_explicit_cleanup(self):self.case('fault')

 def test_failed_open_returns_real_boot_error_and_cleans_up_automatically(self):self.case('openfail')
 def test_live_session_outlives_one_shot_boot_deadline(self):self.case('longlive')
 def test_receive_queue_full_drops_without_overwriting(self):self.case('overflow')
 def test_invalid_bounds_do_not_perform_io_or_poison(self):self.case('bounds')
 def test_initial_identity_and_boot_snapshots_are_immutable(self):self.case('snapshot')
 def test_malformed_bdc_is_dropped_without_delivering_ethernet(self):self.case('malformed')

 def test_live_ownership_refuses_second_session_or_probe_before_io(self):self.case('ownership')

 def test_real_link_event_is_observed_without_claiming_wpa_or_connection(self):self.case('event')
