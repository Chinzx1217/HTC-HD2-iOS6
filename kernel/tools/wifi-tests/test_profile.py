"""Real C runtime bus negotiation, synthetic card/controller/RPC endpoint."""
from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[2]
SRC=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class ProfileTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.temp=tempfile.TemporaryDirectory(prefix='leo-wifi-profile-');cls.addClassCleanup(cls.temp.cleanup)
  cls.binary=Path(cls.temp.name)/'profile'
  subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(SRC),str(Path(__file__).with_name('profile_fixture.c')),str(SRC/'leo_wifi_sdio.c'),str(SRC/'leo_wifi_download.c'),'-o',str(cls.binary)],check=True)
 def run_case(self,name):
  r=subprocess.run([str(self.binary),name],text=True,capture_output=True,timeout=20)
  self.assertEqual(r.returncode,0,r.stdout+r.stderr)
 def test_25mhz_four_bit_only_after_inventory_before_firmware(self):self.run_case('success')
 def test_cis20mhz_caps_requested_rate(self):self.run_case('20mhz')
 def test_cis50mhz_stays_non_highspeed25mhz(self):self.run_case('cap25')
 def test_cis15mhz_selects_pinned_lower_clock(self):self.run_case('15mhz')
 def test_low_speed_with_wide_support_is_accepted(self):self.run_case('low4bit')
 def test_host_width_readback_failure_stops_before_ram(self):self.run_case('host-readback')
 def test_clock_rollback_error_retained_after_verified_download(self):self.run_case('clock-rollback')
 def test_default_probe_stays144khz_one_bit(self):self.run_case('default')
 def test_reserved_speed_fails_before_bus_or_ram_write(self):self.run_case('badrate')
 def test_zero_speed_fails_before_bus_or_ram_write(self):self.run_case('zerorate')
 def test_duplicate_after_invalid_speed_never_authorizes_fast_bus(self):self.run_case('duplicate-invalid')
 def test_duplicate_after_zero_speed_never_authorizes_fast_bus(self):self.run_case('duplicate-zero')
 def test_missing_speed_fails_before_bus_or_ram_write(self):self.run_case('missingrate')
 def test_low_speed_without_wide_support_fails_closed(self):self.run_case('low1bit')
 def test_clock_rpc_error_preserved(self):self.run_case('rpcfault')
 def test_card_width_r5_error_preserved(self):self.run_case('r5fault')
 def test_card_width_readback_required(self):self.run_case('readback')
 def test_bus_restored_after_download_error(self):self.run_case('rollback')
 def test_rollback_error_separate_from_download_error(self):self.run_case('rollbackfault')
if __name__=='__main__':unittest.main()
