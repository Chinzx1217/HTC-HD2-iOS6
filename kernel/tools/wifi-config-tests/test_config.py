"""Host sanitizers over the actual config parser and FAT reader; no device access."""
from pathlib import Path
import os, subprocess, tempfile, unittest
ROOT=Path(__file__).resolve().parents[2]
DRIVER=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class WiFiConfigurationTests(unittest.TestCase):
 def test_real_parser_and_bounded_fat_reader(self):
  for name in ['leo_wifi_config.h','leo_wifi_config.c']:
   self.assertTrue((DRIVER/name).is_file(),name+' implementation is absent')
  with tempfile.TemporaryDirectory(prefix='wifi-config-',dir=os.environ.get('TMPDIR')) as d:
   build=Path(d)
   for src in ['fat_locator.c','leo_wifi_config.c']:
    subprocess.run(['clang','-std=c99','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(DRIVER),'-c',str(DRIVER/src),'-o',str(build/(src+'.o'))],check=True)
   subprocess.run(['clang++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(DRIVER),str(Path(__file__).with_name('config_test.cpp')),str(build/'fat_locator.c.o'),str(build/'leo_wifi_config.c.o'),'-o',str(build/'test')],check=True)
   subprocess.run([str(build/'test')],check=True)
if __name__=='__main__':unittest.main()
