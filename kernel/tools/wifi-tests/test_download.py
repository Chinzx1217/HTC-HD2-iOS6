"""Real pure-C layout/protocol tests; all RAM/topology/MAC fixtures synthetic."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
PLATFORM = ROOT / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'

class DownloadPlanningTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix='hd2-wifi-download-')
        cls.addClassCleanup(cls.temp.cleanup)
        cls.binary = Path(cls.temp.name) / 'download'
        subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror',
                        '-fsanitize=address,undefined', '-Darm=1', '-I' + str(PLATFORM),
                        str(Path(__file__).with_name('download_fixture.c')),
                        str(PLATFORM / 'leo_wifi_download.c'), '-o', str(cls.binary)], check=True)

    def run_case(self, case):
        result = subprocess.run([str(self.binary), case], capture_output=True, text=True, timeout=10)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_places_nonoverlapping_images_and_complementary_token(self):
        self.run_case('layout')

    def test_refuses_incomplete_identity_ram_running_arm_and_overflow(self):
        self.run_case('readiness')

    def test_requires_canonical_nvram_and_exact_nonplaceholder_sourced_mac(self):
        self.run_case('nvram')

    def test_cmd53_segments_never_cross_windows_or_permit_register_addresses(self):
        self.run_case('segments')

if __name__ == '__main__':
    unittest.main()
