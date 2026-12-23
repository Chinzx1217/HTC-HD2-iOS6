#!/usr/bin/env python3
"""Exercise the actual board helper against an in-memory IOKit property sink.
Catches wrong property overload/type, key, bytes/length, missing write, and
incorrect failure/null handling. Full device acceptance is performed in QEMU.
"""
import pathlib,subprocess,tempfile,unittest
ROOT=pathlib.Path(__file__).resolve().parents[3]
HELPER=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoAboutModel.h'
SOURCE=r'''
#include <cstring>
#include <map>
#include <string>
#include <vector>
class IORegistryEntry {
public:
 std::string failKey;
 std::vector<std::string> writes;
 bool byteData;
 std::map<std::string, std::vector<unsigned char> > properties;
 IORegistryEntry(const char *failed=""): failKey(failed), byteData(true) {
  const char *keys[]={"IOPlatformSerialNumber","hw.machine","model","ProductType","AppleLocale"};
  const unsigned char preserved[]={'u','n','c','h','a','n','g','e','d',0};
  for(unsigned i=0;i<5;++i)properties[keys[i]]=std::vector<unsigned char>(preserved,preserved+10);
  const unsigned char region[]={'I','P','/','A',0};
  properties["region-info"]=std::vector<unsigned char>(region,region+5);
  properties["model-number"]=std::vector<unsigned char>(16,0);
 }
 bool setProperty(const char *key,void *value,unsigned length) {
  writes.push_back(key);
  if(failKey==key)return false;
  const unsigned char *p=static_cast<const unsigned char *>(value);
  properties[key]=std::vector<unsigned char>(p,p+length);return true;
 }
 bool setProperty(const char *key,const char *) {writes.push_back(key);byteData=false;return false;}
};
#include "IOS6LeoAboutModel.h"
int main(int argc,char **argv) {
 if(argc!=2)return 99;
 if(!std::strcmp(argv[1],"null"))return ios6leo_publish_about_model(0)?1:0;
 IORegistryEntry provider(!std::strcmp(argv[1],"region-failure")?"region-info":(!std::strcmp(argv[1],"model-failure")?"model-number":""));
 const std::map<std::string,std::vector<unsigned char> > before=provider.properties;
 bool ok=ios6leo_publish_about_model(&provider);
 if(!provider.byteData)return 1;
 if(!std::strcmp(argv[1],"region-failure"))
  return (!ok && provider.writes.size()==1 && provider.writes[0]=="region-info" && provider.properties==before)?0:2;
 if(provider.writes.size()!=2 || provider.writes[0]!="region-info" || provider.writes[1]!="model-number")return 3;
 if(provider.properties.size()!=before.size())return 4;
 for(std::map<std::string,std::vector<unsigned char> >::const_iterator i=before.begin();i!=before.end();++i)
  if(i->first!="region-info" && i->first!="model-number" && provider.properties[i->first]!=i->second)return 5;
 if(provider.properties["region-info"]!=std::vector<unsigned char>(1,0))return 6;
 if(!std::strcmp(argv[1],"model-failure"))
  return (!ok && provider.properties["model-number"]==before.find("model-number")->second)?0:7;
 const unsigned char expected[]={'H','T','C',' ','H','D','2',0};
 if(!ok || provider.properties["model-number"]!=std::vector<unsigned char>(expected,expected+8))return 8;
 return 0;
}
'''
class Publication(unittest.TestCase):
 @classmethod
 def setUpClass(cls):
  cls.tmp=tempfile.TemporaryDirectory(prefix='leo-about-test-');work=pathlib.Path(cls.tmp.name)
  src=work/'test.cpp';src.write_text(SOURCE);cls.exe=work/'test'
  subprocess.run(['/usr/bin/clang++','-std=c++98','-Wall','-Wextra','-Werror','-I',str(HELPER.parent),str(src),'-o',str(cls.exe)],check=True)
 @classmethod
 def tearDownClass(cls):cls.tmp.cleanup()
 def test_replaces_region_then_model_with_nul_terminated_data(self):
  self.assertEqual(subprocess.run([str(self.exe),'success']).returncode,0)
 def test_missing_provider_is_safe(self):
  self.assertEqual(subprocess.run([str(self.exe),'null']).returncode,0)
 def test_region_failure_prevents_model_publication(self):
  self.assertEqual(subprocess.run([str(self.exe),'region-failure']).returncode,0)
 def test_model_failure_is_reported_after_region_clear(self):
  self.assertEqual(subprocess.run([str(self.exe),'model-failure']).returncode,0)
if __name__=='__main__':unittest.main()
