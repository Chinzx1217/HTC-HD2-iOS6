"""Exercise native backlight methods through the actual HTC microP protocol."""
from pathlib import Path
import subprocess,tempfile,unittest
D=Path(__file__).resolve().parents[3]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
class PowerBlankTests(unittest.TestCase):
 def test_short_release_blanks_before_native_callback_and_preserves_native_wake(self):
  s=(D/'IOS7LeoBacklight.cpp').read_text()
  self.assertTrue('void IOS7LeoBacklight::physicalPowerKey(' in s,'missing functional physical Power blanking')
  body=s[s.index('IOReturn IOS7LeoBacklight::setProperties'):s.index('IOReturn IOS7LeoBacklight::newUserClient')]
  physical=s[s.index('void IOS7LeoBacklight::physicalPowerKey('):s.index('void IOS7LeoBacklight::observe(')]
  code=r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include <string>
#include <map>
#include <vector>
#include "IOS6LeoPowerObservation.h"
#include "IOS6LeoBacklightProtocol.h"
#include "IOS6LeoPowerButton.h"
struct Meta{const char*getClassName(){return "mock";}};
struct OSObject{virtual ~OSObject(){}Meta*getMetaClass(){static Meta m;return &m;}};
struct OSNumber:OSObject{uint64_t n;OSNumber(uint64_t v):n(v){}uint64_t unsigned64BitValue(){return n;}};
struct OSSymbol:OSObject{std::string key;OSSymbol(std::string k):key(k){}const char*getCStringNoCopy(){return key.c_str();}};
struct OSDictionary:OSObject{std::map<std::string,OSObject*>v;OSObject*getObject(const char*k){return v[k];}OSObject*getObject(OSSymbol*k){return getObject(k->getCStringNoCopy());}};
struct OSCollectionIterator{std::vector<OSSymbol*>keys;unsigned i=0;static OSCollectionIterator*withCollection(OSDictionary*d){auto*p=new OSCollectionIterator;for(auto&v:d->v)if(v.second)p->keys.push_back(new OSSymbol(v.first));return p;}OSObject*getNextObject(){return i<keys.size()?keys[i++]:0;}void release(){for(auto*k:keys)delete k;delete this;}};
#define OSDynamicCast(t,p) dynamic_cast<t*>(p)
static void IOLog(const char*,...){}
typedef int IOReturn;enum{kIOReturnSuccess=0,kIOReturnBadArgument=-1,kIOReturnIOError=-2,kIOReturnNoMemory=-3,kIOReturnNotReady=-5};
static void IOLockLock(void*){}static void IOLockUnlock(void*){}static bool IOLockTryLock(void*){return true;}
struct Write{uint32_t command;std::vector<uint8_t>data;};
static std::vector<Write> writes;static std::vector<uint32_t> attempts;static unsigned failures;static bool enabled;
static int writer(void*,uint32_t cmd,const uint8_t*data,uint32_t n){writes.push_back({cmd,std::vector<uint8_t>(data,data+n)});if(failures){--failures;return -4;}if(cmd==0x26){assert(n==1);enabled=data[0]!=0;}return 0;}
static int ios6leo_hardware_backlight(uint32_t level){attempts.push_back(level);return leo_microp_set_backlight(level,writer,0);}
class IOS7LeoBacklight{public:
 unsigned notes=0;LeoPowerObservation powerObservation={};void*hardwareLock=(void*)1;
 uint32_t appliedLevel=0,requestedLevel=0;bool appliedKnown=false,requestedKnown=false,displayOn=true;
 bool physicalPressed=false,physicalPressOn=false,physicalBlank=false;uint64_t physicalPressNs=0;unsigned physicalRetries=0;unsigned levelRetries=0,levelRetryTicks=0;
 IOReturn setProperties(OSObject*);IOReturn setDisplayPower(uint32_t);
 void physicalPowerKey(uint32_t,uint64_t);void retryPhysicalBlank();
 void setProperty(OSSymbol*,OSObject*){}void setProperty(const char*,unsigned,int){}
};
'''+body+physical+r'''
static void brightness(IOS7LeoBacklight&b,uint32_t n){OSNumber number(n);OSDictionary d;d.v["brightness"]=&number;assert(b.setProperties(&d)==0);}
static void key(IOS7LeoBacklight&b,uint64_t t,uint64_t hold){b.physicalPowerKey(1,t);b.physicalPowerKey(0,t+hold);}
int main(){IOS7LeoBacklight b;brightness(b,512);assert(enabled);size_t n=attempts.size(),w=writes.size();
 b.physicalPowerKey(1,100000000ULL);assert(attempts.size()==n);b.physicalPowerKey(1,200000000ULL); // repeat cannot rearm
 b.physicalPowerKey(0,300000000ULL);assert(attempts.size()==n+1&&attempts.back()==0&&!enabled&&b.physicalBlank);
 assert(writes.size()==w+1&&writes.back().command==0x26&&writes.back().data==std::vector<uint8_t>{0});
 assert(b.requestedLevel==512&&b.appliedKnown&&b.appliedLevel==0); // no native callback yet
 n=attempts.size();brightness(b,900);assert(!enabled&&attempts.size()==n&&b.physicalBlank);
 brightness(b,0);assert(!b.physicalBlank&&!enabled);n=attempts.size();key(b,1000000000ULL,200000000ULL);assert(attempts.size()==n); // wake press itself never forces unlocked pixels on
 brightness(b,512);assert(enabled);n=attempts.size();key(b,2000000000ULL,LEO_POWER_SHORT_NS);assert(attempts.size()==n&&enabled); // native long press unchanged
 b.physicalPowerKey(0,4000000000ULL);assert(attempts.size()==n);b.physicalPowerKey(1,5000000000ULL);b.physicalPowerKey(0,4000000000ULL);assert(attempts.size()==n); // orphan/wrapped clock
 failures=1;key(b,6000000000ULL,200000000ULL);assert(b.physicalBlank&&!b.appliedKnown&&b.physicalRetries==2&&enabled);
 b.retryPhysicalBlank();assert(!enabled&&b.appliedKnown&&!b.physicalRetries);brightness(b,0);brightness(b,512);
 failures=3;n=attempts.size();key(b,7000000000ULL,200000000ULL);for(int i=0;i<20;i++){brightness(b,900);b.retryPhysicalBlank();}assert(attempts.size()==n+3&&!b.appliedKnown&&!b.physicalRetries&&enabled&&b.physicalBlank);
 failures=0;assert(b.setDisplayPower(1)==0&&!b.physicalBlank&&enabled);n=attempts.size();b.retryPhysicalBlank();assert(attempts.size()==n);
 failures=1;key(b,8000000000ULL,200000000ULL);assert(b.physicalRetries==2);assert(b.setDisplayPower(1)==0&&!b.physicalRetries&&enabled);n=attempts.size();b.retryPhysicalBlank();assert(attempts.size()==n);
 key(b,9000000000ULL,200000000ULL);assert(b.physicalBlank&&!enabled);assert(b.setDisplayPower(0)==0&&!b.physicalBlank&&!b.displayOn);n=attempts.size();key(b,10000000000ULL,200000000ULL);assert(attempts.size()==n);assert(b.setDisplayPower(1)==0&&enabled);
 failures=1;assert(b.setDisplayPower(0)==kIOReturnIOError&&!b.displayOn&&!b.appliedKnown);brightness(b,700);assert(!enabled&&b.requestedKnown&&b.requestedLevel==700);
 puts("real Power short-release microP off, stale-frame suppression, native wake, long press and bounded failure retry PASS");}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'test.cpp').write_text(code)
   subprocess.run(['c++','-std=c++11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I',str(D),str(p/'test.cpp'),'-o',str(p/'test')],check=True)
   subprocess.run([str(p/'test')],check=True)
if __name__=='__main__':unittest.main()
