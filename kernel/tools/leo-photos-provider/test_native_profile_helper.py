"""Execute the actual production profile helper body with bounded host API doubles.

This is a native helper contract test, not a test of real XNU OSObject internals,
MAC registration, AMFI service execution, or Sandbox permission decisions.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

HERE=Path(__file__).parent
PROVIDER=HERE.parents[1]/"xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS6LeoPhotoIntegrity.cpp"
PRELUDE=r'''
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>
class OSObject {public:virtual ~OSObject(){}};
class OSString:public OSObject {
 std::string value;
public:explicit OSString(const char *v):value(v){} const char *getCStringNoCopy(){return value.c_str();}
};
class OSBoolean:public OSObject {
 bool value;
public:explicit OSBoolean(bool v):value(v){} bool isTrue(){return value;}
};
class OSArray:public OSObject {
public:std::vector<OSObject *> items;
 unsigned getCount(){return unsigned(items.size());}
 OSObject *getObject(unsigned i){return i<items.size()?items[i]:0;}
};
class OSDictionary {
public:std::map<std::string,OSObject *> objects;
 OSObject *getObject(const char *key){auto i=objects.find(key);return i==objects.end()?0:i->second;}
};
#define OSDynamicCast(type,object) dynamic_cast<type *>(object)
struct LeoPhotosCredentialRecord {
 OSDictionary *dictionary;unsigned refs;
 void retain(){++refs;}void release(){assert(refs>1);--refs;}
};
struct label {LeoPhotosCredentialRecord *record;};
struct credential {label *cr_label;bool verified;};
typedef credential *kauth_cred_t;
static bool gRegistered=true;static int gSlot=0;
static long mac_label_get(label *l,int slot){assert(slot==0);return reinterpret_cast<long>(l->record);}
static LeoPhotosCredentialRecord *copy_record(kauth_cred_t c){
 if(!c||!c->cr_label||!c->verified||!c->cr_label->record)return 0;
 c->cr_label->record->retain();return c->cr_label->record;
}
static bool failAllocation;static unsigned allocations,frees;
static void *IOMalloc(size_t n){if(failAllocation)return 0;void *p=std::malloc(n);if(p)++allocations;return p;}
static void IOFree(void *p,size_t){++frees;std::free(p);}
'''
MAIN=r'''
#define CHECK(x) do{if(!(x)){std::cerr<<"failed line "<<__LINE__<<": "<<#x<<"\n";return 1;}}while(0)
int main(int argc,char **argv){
 if(argc!=2)return 90;
 OSDictionary dictionary;LeoPhotosCredentialRecord record={&dictionary,1};
 label protectedLabel={&record},absentLabel={0};
 credential ordinary={&absentLabel,false},invalid={&protectedLabel,false},valid={&protectedLabel,true};
 char **table=reinterpret_cast<char **>(1);int platform=777;
 std::string scenario=argv[1];
 if(scenario=="absence"){
  CHECK(leo_photos_copy_seatbelt_profiles(&ordinary,&table,&platform)==0);
  CHECK(!table&&platform==0);
  CHECK(leo_photos_copy_seatbelt_profiles(&invalid,&table,&platform)==-1);
  CHECK(!table&&platform==0);
  CHECK(leo_photos_copy_seatbelt_profiles(0,&table,&platform)==0);
  CHECK(!table&&platform==0);
 }else if(scenario=="types"){
  CHECK(leo_photos_copy_seatbelt_profiles(&valid,&table,&platform)==0&&!table&&platform==0);
  OSBoolean yes(true);OSString name("MobileSlideShow");OSArray profiles;profiles.items.push_back(&name);
  dictionary.objects["platform-application"]=&yes;dictionary.objects["seatbelt-profiles"]=&profiles;
  CHECK(leo_photos_copy_seatbelt_profiles(&valid,&table,&platform)==1);
  CHECK(table&&platform==1&&!std::strcmp(table[0],"MobileSlideShow"));
  CHECK(record.refs==1); // caller's real credential ownership keeps borrowed strings alive
  leo_photos_free_seatbelt_profiles(1,table);
  dictionary.objects["seatbelt-profiles"]=&name;
  CHECK(leo_photos_copy_seatbelt_profiles(&valid,&table,&platform)==-1&&!table);
  dictionary.objects["seatbelt-profiles"]=&profiles;profiles.items[0]=&yes;
  CHECK(leo_photos_copy_seatbelt_profiles(&valid,&table,&platform)==-1&&!table);
  profiles.items.clear();
  CHECK(leo_photos_copy_seatbelt_profiles(&valid,&table,&platform)==0&&!table);
 }else if(scenario=="failure"){
  OSString name("MobileSlideShow");OSArray profiles;profiles.items.push_back(&name);
  dictionary.objects["seatbelt-profiles"]=&profiles;failAllocation=true;
  CHECK(leo_photos_copy_seatbelt_profiles(&valid,&table,&platform)==-1&&!table);
  CHECK(leo_photos_copy_seatbelt_profiles(&valid,0,&platform)==-1);
  CHECK(leo_photos_copy_seatbelt_profiles(&valid,&table,0)==-1);
 }else return 91;
 CHECK(record.refs==1&&allocations==frees);
 std::cout<<"ok "<<scenario<<"\n";return 0;
}
'''
def production_function(text,marker):
    start=text.index(marker)
    body=text.index("{",start)
    depth=1;end=body+1
    while depth:
        if text[end]=="{":depth+=1
        elif text[end]=="}":depth-=1
        end+=1
    return text[start:end]

class NativeProfileHelperTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not shutil.which("clang++"):raise unittest.SkipTest("clang++ required")
        cls.temp=tempfile.TemporaryDirectory(prefix="leo-native-profile-helper-")
        cls.directory=Path(cls.temp.name);text=PROVIDER.read_text()
        functions="\n".join(production_function(text,marker) for marker in (
            'extern "C" int leo_photos_copy_seatbelt_profiles',
            'extern "C" void leo_photos_free_seatbelt_profiles'))
        source=cls.directory/"helper.cpp";source.write_text(PRELUDE+functions+MAIN)
        cls.executable=cls.directory/"helper"
        r=subprocess.run(["clang++","-std=c++11","-Wall","-Wextra","-Wno-unused-variable",
            "-Wno-unused-function","-fsanitize=address,undefined","-fno-omit-frame-pointer",
            str(source),"-o",str(cls.executable)],capture_output=True,text=True)
        if r.returncode:raise AssertionError(r.stdout+r.stderr)
    @classmethod
    def tearDownClass(cls):cls.temp.cleanup()
    def run_case(self,name):
        r=subprocess.run([str(self.executable),name],capture_output=True,text=True)
        self.assertEqual(r.returncode,0,r.stdout+r.stderr)
    def test_actual_helper_distinguishes_ordinary_absence_from_invalid_protected_record(self):self.run_case("absence")
    def test_actual_helper_preserves_native_array_types_and_borrowed_string_lifetime(self):self.run_case("types")
    def test_actual_helper_allocation_failure_and_table_cleanup(self):self.run_case("failure")
