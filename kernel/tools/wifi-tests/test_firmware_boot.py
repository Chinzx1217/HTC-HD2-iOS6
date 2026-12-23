"""Actual production MMIO runtime, ASan/UBSan, synthetic hardware only."""
from pathlib import Path
import subprocess
import tempfile
import unittest
ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class FirmwareBootTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.temp = tempfile.TemporaryDirectory(prefix='hd2-wifi-runtime-')
  cls.addClassCleanup(cls.temp.cleanup)
  cls.binary = Path(cls.temp.name) / 'runtime'
  subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror','-Darm=1','-fsanitize=address,undefined','-I'+str(SRC),str(Path(__file__).with_name('boot_fixture.c')),str(SRC/'leo_wifi_sdio.c'),str(SRC/'leo_wifi_download.c'),'-o',str(cls.binary)],check=True)
 def case(self,name):
  r=subprocess.run([str(self.binary),name],capture_output=True,text=True,timeout=20)
  self.assertEqual(r.returncode,0,r.stdout+r.stderr)
 def test_boot_release_ht_f2_and_real_cdc_version_mac_responses(self):self.case('success')
 def test_factory_policy_cannot_accept_laa_configuration(self):self.case('policy')
 def test_ht_timeout_cleans_up(self):self.case('ht')
 def test_f2_ready_timeout_cleans_up(self):self.case('f2')
 def test_protocol_mismatch_cleans_up(self):self.case('protocol')
 def test_mismatched_cdc_request_is_bounded(self):self.case('request')
 def test_cdc_error_is_not_success(self):self.case('cdcerror')
 def test_returned_mac_must_match_declared_configuration(self):self.case('mac')
 def test_bad_sdpcm_complement_is_rejected(self):self.case('header')
 def test_bad_sdpcm_offset_is_rejected(self):self.case('offset')
 def test_no_tx_credit_never_transmits(self):self.case('credit')
 def test_bad_cdc_output_length_is_rejected(self):self.case('length')
 def test_f2_r5_failure_cleans_up(self):self.case('r5')

 def test_linux_bootstrap_credit_sends_without_initial_event(self):self.case('bootstrap')

 def test_r5_faults_across_boot_control_and_f2_keep_cleanup(self):self.case('faults')
 def test_rx_sequence_jump_is_rejected(self):self.case('sequence')
 def test_oversized_frame_is_rejected_before_body_read(self):self.case('oversize')
 def test_version_without_terminator_is_not_valid(self):self.case('nonul')
 def test_stalled_f2_clock_has_poll_bound_and_cleanup(self):self.case('stalled')
 def test_whole_boot_deadline_has_independent_cleanup(self):self.case('deadline')
 def test_small_f2_capability_splits_real_fifo_transfers(self):self.case('smallcap')
 def test_inadequate_f2_capability_refuses_arm_release(self):self.case('badcap')
 def test_no_protocol_readiness_never_transmits(self):self.case('noprotocol')
 def test_global_flow_control_never_transmits(self):self.case('flow')
 def test_cleanup_failure_is_retained_after_valid_queries(self):self.case('cleanup')

 def test_mac_query_accepts_bounded_buffer_with_six_byte_mac_prefix(self):self.case('macbuffer')
