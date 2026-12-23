import ctypes as c
from pathlib import Path
import subprocess,tempfile,unittest
HERE=Path(__file__).resolve().parent
class State(c.Structure):
 _fields_=[(n,c.c_int)for n in ('available','config_known','config_result','stopped','firmware','native','eligible','ipv4_kind')]
class Link(c.Structure):
 _fields_=[('eligible',c.c_ubyte),('generation',c.c_ulonglong),('name',c.c_char*5)]
class ModelTests(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.lib=None
  if not(HERE/'model.c').exists():return
  cls.tmp=tempfile.TemporaryDirectory();cls.addClassCleanup(cls.tmp.cleanup)
  out=Path(cls.tmp.name)/'model.dylib'
  subprocess.run(['cc','-dynamiclib','-std=c99','-Wall','-Wextra','-Werror','-I'+str(HERE.parent/'leo-wifi-dhcp'),str(HERE/'model.c'),'-o',str(out)],check=True)
  cls.lib=c.CDLL(str(out));cls.lib.leo_wifi_ui_status.argtypes=[c.POINTER(State)];cls.lib.leo_wifi_ui_status.restype=c.c_int
  cls.lib.leo_wifi_ui_same_link.argtypes=[c.POINTER(Link),c.POINTER(Link)];cls.lib.leo_wifi_ui_same_link.restype=c.c_int
  cls.lib.leo_wifi_ui_ipv4_kind.argtypes=[c.POINTER(c.c_ubyte)];cls.lib.leo_wifi_ui_ipv4_kind.restype=c.c_int
 def setUp(self):self.assertIsNotNone(self.lib,'Wi-Fi status model not implemented')
 def status(self,**changes):
  state=State(1,1,0,0,1,1,1,2)
  for k,v in changes.items():setattr(state,k,v)
  before=bytes(state);answer=self.lib.leo_wifi_ui_status(c.byref(state));self.assertEqual(bytes(state),before);return answer
 def test_absent_service_cannot_show_connected(self):self.assertEqual(self.status(available=0),0)
 def test_missing_configuration_wins_over_old_link_and_address(self):self.assertEqual(self.status(config_result=1),2)
 def test_invalid_configuration_cannot_show_connected(self):
  for value in (-1,-2):self.assertEqual(self.status(config_result=value),3)
 def test_unknown_configuration_is_initializing(self):self.assertEqual(self.status(config_known=0),1)
 def test_stopped_worker_cannot_show_a_stale_connected_link(self):self.assertEqual(self.status(stopped=1),4)
 def test_firmware_and_native_readiness_do_not_prove_association(self):self.assertEqual(self.status(eligible=0),5)
 def test_firmware_loading_cannot_show_old_ip(self):self.assertEqual(self.status(firmware=0),1)
 def test_no_native_interface_cannot_show_old_ip(self):self.assertEqual(self.status(native=0),1)
 def test_qualified_association_waits_for_real_address(self):self.assertEqual(self.status(ipv4_kind=0),6)
 def test_qualified_association_with_real_ipv4_is_addressed_not_internet(self):self.assertEqual(self.status(),7)
 def test_link_local_is_identified_separately(self):self.assertEqual(self.status(ipv4_kind=1),8)
 def test_changed_generation_or_interface_invalidates_read_address(self):
  before=Link(1,8,b'en0');after=Link(1,8,b'en0')
  self.assertEqual(self.lib.leo_wifi_ui_same_link(c.byref(before),c.byref(after)),1)
  for eligible,generation,name in ((1,9,b'en0'),(1,8,b'en1'),(0,8,b'en0'),(1,0,b'en0')):
   after=Link(eligible,generation,name);self.assertEqual(self.lib.leo_wifi_ui_same_link(c.byref(before),c.byref(after)),0)
 def test_ipv4_classification_rejects_unspecified_loopback_multicast(self):
  for raw,want in (((0,0,0,0),0),((127,0,0,1),0),((224,0,0,1),0),((255,255,255,255),0),((169,254,1,2),1),((10,0,2,15),2)):
   self.assertEqual(self.lib.leo_wifi_ui_ipv4_kind((c.c_ubyte*4)(*raw)),want)
if __name__=='__main__':unittest.main()
