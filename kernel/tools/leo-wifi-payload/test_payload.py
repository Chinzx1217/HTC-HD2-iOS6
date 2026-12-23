import hashlib,os,tempfile,unittest,json,subprocess,sys
from pathlib import Path
import payload
ASSETS=Path('/workspace/HD2/private-reference/analysis/ios6-run33-wifi-20261016/authentic-inputs')
class PayloadTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.ruu=(ASSETS.parent/'ruu-wifi-members/rtecdc.bin/rtecdc.bin').read_bytes();cls.fw=(ASSETS/'fw_bcm4329.bin').read_bytes();cls.board=(ASSETS/'linux-board-nvram-unmodified.txt').read_bytes()
 def test_real_pinned_inputs_preserve_every_board_value(self):
  p=payload.build(self.fw,self.board,'02:6f:84:09:11:31')
  entries=p['nvram'].split(b'\0');self.assertEqual(entries[0],b'macaddr=02:6f:84:09:11:31')
  self.assertEqual(entries[1:-2],self.board.splitlines());self.assertEqual(entries[-2:],[b'',b''])
  self.assertEqual(p['firmware'],self.fw);self.assertEqual(p['policy'],2)
 def test_changed_or_mixed_firmware_board_rejected(self):
  for fw,board in [(self.fw[:-1],self.board),(b'x'+self.fw[1:],self.board),(self.fw,self.board.replace(b'pa0maxpwr=68',b'pa0maxpwr=72')),(self.fw,self.board+b'macaddr=00:11:22:33:44:55\n')]:
   with self.assertRaises(ValueError):payload.build(fw,board,'02:6f:84:09:11:31')
 def test_explicit_laa_policy_rejects_placeholder_multicast_factory_or_malformed(self):
  for mac in ['00:11:22:33:44:55','00:00:00:00:00:00','ff:ff:ff:ff:ff:ff','03:6f:84:09:11:31','00:26:84:09:11:31','02:6f:84:09:11','02:6f:84:09:11:GG',' 02:6f:84:09:11:31']:
   with self.assertRaises(ValueError):payload.build(self.fw,self.board,mac)
 def test_port_identity_is_persisted_once_and_never_replaced(self):
  with tempfile.TemporaryDirectory() as d:
   path=Path(d)/'identity.json';a=payload.identity(path);before=path.read_bytes();b=payload.identity(path)
   self.assertEqual(a,b);self.assertEqual(path.read_bytes(),before);self.assertEqual(int(a['mac'][:2],16)&3,2)
   path.write_text('{}')
   with self.assertRaises(ValueError):payload.identity(path)
 def test_emitted_bytes_are_exact_and_not_factory_claims(self):
  p=payload.build(self.fw,self.board,'02:6f:84:09:11:31');text=payload.render(p)
  self.assertIn('leo_wifi_port_mac',text);self.assertIn('LOCALLY ADMINISTERED',text)
  self.assertNotIn('factory MAC',text);self.assertEqual(text.count('0x'),len(self.fw)+len(p['nvram'])+6)
 def test_explicit_stock_ruu_preserves_same_board_and_port_mac(self):
  try:p=payload.build(self.ruu,self.board,'02:6f:84:09:11:31',firmware_profile='stock-ruu')
  except (TypeError,ValueError)as e:self.fail('stock-ruu profile unavailable: '+str(e))
  cm=payload.build(self.fw,self.board,'02:6f:84:09:11:31')
  self.assertEqual(p['firmware'],self.ruu);self.assertEqual(p['nvram'],cm['nvram']);self.assertEqual(p['mac'],cm['mac'])
 def test_each_profile_rejects_other_firmware_and_size_or_digest_mutation(self):
  for profile,fw,other in [('cm',self.fw,self.ruu),('stock-ruu',self.ruu,self.fw)]:
   for wrong in [other,fw[:-1],b'x'+fw[1:]]:
    with self.assertRaises(ValueError):payload.build(wrong,self.board,'02:6f:84:09:11:31',firmware_profile=profile)
  with self.assertRaises(ValueError):payload.build(self.ruu,self.board,'02:6f:84:09:11:31',firmware_profile='unknown')
 def test_default_cm_and_explicit_ruu_cli_manifests_reuse_existing_identity(self):
  identity={'version':1,'kind':payload.KIND,'mac':'02:6f:84:09:11:31'}
  with tempfile.TemporaryDirectory()as d:
   root=Path(d);ident=root/'PORT-IDENTITY.json';ident.write_text(json.dumps(identity));before=ident.read_bytes()
   for profile,fw,size,version in [('cm',ASSETS/'fw_bcm4329.bin',238296,'4.218.161.0'),('stock-ruu',ASSETS.parent/'ruu-wifi-members/rtecdc.bin/rtecdc.bin',251976,'4.218.93.0')]:
    out=root/(profile+'.inc');manifest=root/(profile+'.json');cmd=[sys.executable,str(Path(payload.__file__)),'--firmware',str(fw),'--board',str(ASSETS/'linux-board-nvram-unmodified.txt'),'--identity',str(ident),'--output',str(out),'--manifest',str(manifest)]
    if profile!='cm':cmd+=['--firmware-profile',profile]
    r=subprocess.run(cmd,capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
    m=json.loads(manifest.read_text());self.assertEqual(m['firmware_profile'],profile);self.assertEqual(m['firmware_version'],version);self.assertEqual(m['firmware_bytes'],size);self.assertEqual(m['firmware_sha256'],hashlib.sha256(fw.read_bytes()).hexdigest());self.assertEqual(m['identity'],identity);self.assertEqual(m['board_text_sha256'],payload.BOARD_SHA)
    self.assertFalse(m['hardware_mac_measured']);self.assertFalse(m['firmware_executed']);self.assertFalse(m['network_connected']);self.assertFalse(m['rf_values_changed']);self.assertEqual(m['header_sha256'],hashlib.sha256(out.read_bytes()).hexdigest());self.assertEqual(ident.read_bytes(),before)
 def test_profile_version_and_static_supplicant_evidence_are_exact(self):
  profiles=getattr(payload,'FIRMWARE_PROFILES',{})
  self.assertEqual(set(profiles),{'cm','stock-ruu'})
  for name,blob,offset,version in [('cm',self.fw,160021,'4.218.161.0'),('stock-ruu',self.ruu,176625,'4.218.93.0')]:
   p=profiles[name];self.assertEqual(p['version'],version);self.assertEqual(p['version_offset'],offset);self.assertEqual(blob[offset:offset+len(version)+1],version.encode()+b'\0');self.assertEqual(p['sup_wpa_string_present'],b'sup_wpa\0'in blob)
 def test_stock_profile_never_creates_a_new_port_identity(self):
  with tempfile.TemporaryDirectory()as d:
   root=Path(d);ident=root/'missing.json';out=root/'payload.inc';manifest=root/'manifest.json'
   cmd=[sys.executable,str(Path(payload.__file__)),'--firmware-profile','stock-ruu','--firmware',str(ASSETS.parent/'ruu-wifi-members/rtecdc.bin/rtecdc.bin'),'--board',str(ASSETS/'linux-board-nvram-unmodified.txt'),'--identity',str(ident),'--output',str(out),'--manifest',str(manifest)]
   r=subprocess.run(cmd,capture_output=True,text=True);self.assertNotEqual(r.returncode,0);self.assertIn('requires the existing PORT-IDENTITY',r.stderr);self.assertFalse(ident.exists());self.assertFalse(out.exists());self.assertFalse(manifest.exists())
if __name__=='__main__':unittest.main()
