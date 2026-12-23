"""Actual production MMIO runtime, ASan/UBSan, synthetic hardware only."""
from pathlib import Path
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class RuntimeTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.temp = tempfile.TemporaryDirectory(prefix='hd2-wifi-runtime-')
  cls.addClassCleanup(cls.temp.cleanup)
  cls.binary = Path(cls.temp.name) / 'runtime'
  subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Darm=1','-fsanitize=address,undefined','-I'+str(SRC),str(Path(__file__).with_name('runtime_fixture.c')),str(SRC/'leo_wifi_sdio.c'),str(SRC/'leo_wifi_download.c'),'-o',str(cls.binary)],check=True)
 def case(self,name):
  r=subprocess.run([str(self.binary),name],capture_output=True,text=True,timeout=20)
  self.assertEqual(r.returncode,0,r.stdout+r.stderr)
 def test_prepare_disables_live_arm_and_resets_down_ram(self):self.case('prepare')
 def test_default_diagnostic_performs_no_core_writes(self):self.case('default')
 def test_incomplete_inventory_never_authorizes_core_writes(self):self.case('incomplete')
 def test_busy_initiator_stops_before_ram_reset(self):self.case('busy')
 def test_live_arm_state_change_stops_before_ram_reset(self):self.case('flip')
 def test_r5_failure_at_each_register_phase_preserves_cleanup(self):self.case('faults')
 def test_stalled_clock_has_poll_bound_and_cleanup(self):self.case('stalled')

 def test_download_and_readback_every_firmware_nvram_padding_token_byte(self):self.case('download')
 def test_dataend_count_zero_without_txfifoempty_is_valid(self):self.case('dataend-no-empty')
 def test_invalid_mac_never_reaches_ram_writes(self):self.case('badpayload')
 def test_readback_mismatch_stops_with_invalid_token(self):self.case('readback')
 def test_token_readback_mismatch_never_reports_verified(self):self.case('token')
 def test_short_transmit_never_reports_verified(self):self.case('shorttx')
 def test_dirty_transmit_fifo_never_reports_verified(self):self.case('dirtytx')
 def test_early_dataend_never_reports_verified(self):self.case('earlyend')
 def test_live_arm_change_during_download_stops(self):self.case('ramflip')

 def test_download_faults_across_image_regions_preserve_primary_and_cleanup(self):self.case('downloadfaults')
 def test_download_whole_phase_deadline_stops_and_powers_off(self):self.case('deadline')
 def test_datactrl_stop_failure_is_retained_separately(self):self.case('stopfail')

 def test_physical_already_reset_arm_state_one_does_not_block_ram_preparation(self):self.case('heldreset')
 def test_initiator_busy_is_bounded_and_stops_before_ram_reset(self):self.case('initiatorbusy')
