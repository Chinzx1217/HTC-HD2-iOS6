import tempfile,unittest
from pathlib import Path
import configure
class ConfigureTests(unittest.TestCase):
 def test_wpa2_uses_ssid_bytes_and_no_passphrase_in_file(self):
  data=configure.config_bytes(b'IEEE','password')
  self.assertEqual(data,b'SSID_HEX=49454545\nSECURITY=WPA2_PSK\nPMK_HEX=f42c6fc52df0ebef9ebb4b90b38a5f902e83fe1b135a70e23aed762e9710a12e\n')
  self.assertNotIn(b'password',data)
 def test_open_is_explicit_and_contains_no_key(self):
  self.assertEqual(configure.config_bytes(b'example',None,open_network=True),b'SSID_HEX=6578616d706c65\nSECURITY=OPEN\n')
  with self.assertRaises(ValueError):configure.config_bytes(b'example',None)
  with self.assertRaises(ValueError):configure.config_bytes(b'example','password',open_network=True)
 def test_invalid_inputs_rejected(self):
  for ssid,pw in [(b'','password'),(b'x'*33,'password'),(b'x','short'),(b'x','x'*64),(b'x','pass\nword')]:
   with self.assertRaises(ValueError):configure.config_bytes(ssid,pw)
 def test_output_preserves_existing_configuration(self):
  with tempfile.TemporaryDirectory()as d:
   p=Path(d)/'HD2WIFI.CFG';configure.write_new(p,b'one')
   with self.assertRaises(FileExistsError):configure.write_new(p,b'two')
   self.assertEqual(p.read_bytes(),b'one')
if __name__=='__main__':unittest.main()
