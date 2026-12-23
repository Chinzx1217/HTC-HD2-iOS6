from pathlib import Path
import subprocess,tempfile,unittest
ROOT=Path(__file__).resolve().parents[3]/"xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform"
class GaugeReadOnlyTests(unittest.TestCase):
 def test_failed_sample_removes_previous_measurement_properties(self):
  code=r"""
#include <stdint.h>
#include <map>
#include <string>
#if __has_include("IOS6LeoBatteryProperties.h")
#include "IOS6LeoBatteryProperties.h"
struct Registry {
 std::map<std::string,uint64_t> values;
 void setProperty(const char *key,unsigned long long value,unsigned){values[key]=value;}
 void removeProperty(const char *key){values.erase(key);}
};
int main(){
 Registry registry;
 LeoGaugeReading reading={0x83,1875,256,3904,-99,32767};
 leo_gauge_publish_measurements(&registry,&reading);
 if(registry.values.size()!=6 || registry.values["VoltageMillivolts"]!=3904 ||
    registry.values["CurrentMilliamps"]!=(uint64_t)(int64_t)-99)return 1;
 leo_gauge_publish_measurements(&registry,0);
 if(!registry.values.empty())return 2;
 return 0;
}
#else
int main(){return 8;}
#endif
"""
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/"test.cpp").write_text(code)
   subprocess.run(["c++","-fsanitize=address,undefined","-I",str(ROOT),str(p/"test.cpp"),"-o",str(p/"test")],check=True)
   r=subprocess.run([str(p/"test")],capture_output=True,text=True)
   self.assertEqual(r.returncode,0,r.stderr or "measurement publication did not invalidate stale properties")
 def test_unready_or_disconnected_gauge_never_decodes_as_valid(self):
  code=r"""
#include <stdint.h>
#include "IOS6LeoGaugeReading.h"
int main(){
 uint8_t raw[10]={0x75,0x30,0x10,0,0x64,0,0xfc,0x10,0x7f,0xff};
 LeoGaugeReading v;
 const uint8_t unready[]={0,1,2,0x40,0x41,0x42};
 for(unsigned i=0;i<sizeof(unready);i++)if(leo_gauge_decode(unready[i],raw,&v))return 1;
 for(unsigned i=0;i<10;i++)raw[i]=255;
 if(leo_gauge_decode(3,raw,&v))return 2;
 if(leo_gauge_decode(255,raw,&v))return 3;
 return 0;
}
"""
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/"test.cpp").write_text(code)
   subprocess.run(["c++","-fsanitize=address,undefined","-I",str(ROOT),str(p/"test.cpp"),"-o",str(p/"test")],check=True)
   r=subprocess.run([str(p/"test")],capture_output=True,text=True)
   self.assertEqual(r.returncode,0,r.stderr or "unready/disconnected gauge was reported valid")
 def test_ds2746_acr_preserves_unsigned_counter_above_32767(self):
  # DS2746 Rev4 figure9: 16-bit counter 0000..FFFF; CURRENT is signed, ACR is not.
  code=r"""
#include <stdint.h>
#include "IOS6LeoGaugeReading.h"
int main(){
 uint8_t raw[10]={0x10,0,0x10,0,0x64,0,0xfc,0x10,0x80,0};
 LeoGaugeReading reading;
 if(!leo_gauge_decode(0x73,raw,&reading) || reading.accumulatorRaw!=32768)return 1;
 raw[8]=raw[9]=255;
 if(!leo_gauge_decode(0x73,raw,&reading) || reading.accumulatorRaw!=65535)return 2;
 if(reading.currentMA!=-99)return 3;
 return 0;
}
"""
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/"test.cpp").write_text(code)
   subprocess.run(["c++","-fsanitize=address,undefined","-I",str(ROOT),str(p/"test.cpp"),"-o",str(p/"test")],check=True)
   r=subprocess.run([str(p/"test")],capture_output=True,text=True)
   self.assertEqual(r.returncode,0,r.stderr or "unsigned DS2746 ACR was decoded as a negative counter")
 def test_linux_units_without_soc_or_acr_calibration(self):
  self.assertTrue((ROOT/"IOS6LeoGaugeReading.h").exists(),"read-only gauge decoder missing")
  code=r"""
#include <stdint.h>
#include "IOS6LeoGaugeReading.h"
int main(){uint8_t raw[10]={0x75,0x30,0x10,0,0x64,0,0xfc,0x10,0x7f,0xff};LeoGaugeReading v; if(!leo_gauge_decode(0x83,raw,&v)||v.voltageMV!=3904||v.currentMA!=-99||v.temperatureADC!=1875||v.idADC!=256||v.accumulatorRaw!=32767)return 1;raw[6]=3;raw[7]=0xf0;if(!leo_gauge_decode(0x83,raw,&v)||v.currentMA!=99)return 2;for(unsigned i=0;i<10;i++)raw[i]=255;if(leo_gauge_decode(255,raw,&v))return 3;return 0;}
"""
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/"test.cpp").write_text(code);subprocess.run(["c++","-fsanitize=address,undefined","-I",str(ROOT),str(p/"test.cpp"),"-o",str(p/"test")],check=True);r=subprocess.run([str(p/"test")],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
if __name__=="__main__":unittest.main()
