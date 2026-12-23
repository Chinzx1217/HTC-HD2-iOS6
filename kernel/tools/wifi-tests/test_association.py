"""Actual production MMIO runtime, ASan/UBSan, synthetic hardware only."""
from pathlib import Path
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class AssociationTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.temp = tempfile.TemporaryDirectory(prefix='hd2-wifi-runtime-')
  cls.addClassCleanup(cls.temp.cleanup)
  cls.binary = Path(cls.temp.name) / 'runtime'
  subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Darm=1','-fsanitize=address,undefined','-I'+str(SRC),str(Path(__file__).with_name('association_fixture.c')),str(SRC/'leo_wifi_sdio.c'),str(SRC/'leo_wifi_download.c'),'-o',str(cls.binary)],check=True)
 def case(self,name):
  r=subprocess.run([str(self.binary),name],capture_output=True,text=True,timeout=20)
  self.assertEqual(r.returncode,0,r.stdout+r.stderr)
 def test_explicit_open_requires_matching_real_events(self):self.case('open')
 def test_wpa2_requires_keyed_supplicant_event(self):self.case('wpa')
 def test_unsupported_supplicant_does_not_join_or_downgrade(self):self.case('unsupported')
 def test_failed_handshake_never_publishes_link(self):self.case('keyfail')
 def test_association_deadline_expires_without_transport_poison(self):self.case('timeout')
 def test_invalid_configuration_never_touches_hardware(self):self.case('invalid')
 def test_real_scan_command_events_and_results(self):self.case('scan')
 def test_malformed_scan_results_rejected(self):self.case('badscan')
 def test_stale_event_candidate_requires_current_firmware_ssid(self):self.case('wrongssid')
 def test_reconnect_resets_security_and_prior_qualification(self):self.case('reconnect')
 def test_each_cdc_setup_failure_retains_error_and_stops_join(self):self.case('faultsteps')
 def test_real_transport_failure_during_join_poison_requires_close(self):self.case('transport')
 def test_link_candidate_requires_current_firmware_bssid(self):self.case('wrongbssid')
 def test_scan_information_elements_cannot_escape_record(self):self.case('badie')
 def test_scan_output_capacity_reports_explicit_truncation(self):self.case('truncated')
