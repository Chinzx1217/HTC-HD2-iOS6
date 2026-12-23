"""Observe real power methods across success, partial failure and lock contention."""
from pathlib import Path
import subprocess,tempfile,unittest
SOURCE=Path(__file__).resolve().parents[3]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS7LeoBacklight.cpp'
class BacklightObservationTests(unittest.TestCase):
 def test_snapshot_preserves_requests_errors_and_reports_busy_without_io(self):
  text=SOURCE.read_text();a=text.index('IOReturn IOS7LeoBacklight::setProperties');b=text.index('IOReturn IOS7LeoBacklight::newUserClient',a);body=text[a:b]
  if 'IOReturn IOS7LeoBacklight::setDisplayPower' not in body:body+='\nIOReturn IOS7LeoBacklight::setDisplayPower(uint32_t){return kIOReturnBadArgument;}\n'
  observation=text[text.index('void IOS7LeoBacklight::observe'):text.index('extern "C" IOReturn ios6leo_display_power')]
  code=r'''
#include <stdint.h>
#include <string.h>
#include "IOS6LeoPowerObservation.h"
#include <stdio.h>
#include <string>
#include <map>
#include <vector>
#define REQUIRE(c) do{if(!(c)){fprintf(stderr,"line%d %s\n",__LINE__,#c);return 1;}}while(0)
struct Meta {const char*getClassName(){return "stub";}};
struct OSObject {virtual ~OSObject(){}Meta*getMetaClass(){static Meta m;return &m;}};
struct OSNumber:OSObject {uint64_t n;OSNumber(uint64_t v):n(v){}uint64_t unsigned64BitValue(){return n;}};
struct OSSymbol:OSObject {std::string key;OSSymbol(std::string k):key(k){}const char*getCStringNoCopy(){return key.c_str();}};
struct OSDictionary:OSObject {std::map<std::string,OSObject*>values;OSObject*getObject(const char*k){return values[k];}OSObject*getObject(OSSymbol*k){return getObject(k->getCStringNoCopy());}};
struct OSCollectionIterator {std::vector<OSSymbol*>keys;unsigned i=0;static OSCollectionIterator*withCollection(OSDictionary*d){auto*x=new OSCollectionIterator;for(auto&v:d->values)if(v.second)x->keys.push_back(new OSSymbol(v.first));return x;}OSObject*getNextObject(){return i<keys.size()?keys[i++]:0;}void release(){for(auto*k:keys)delete k;delete this;}};
#define OSDynamicCast(t,p) dynamic_cast<t*>(p)
#define IOLog(...) ((void)0)
typedef int IOReturn;enum{kIOReturnBadArgument=-1,kIOReturnIOError=-2,kIOReturnNoMemory=-3,kIOReturnSuccess=0,kIOReturnNotReady=-5};
static bool snapshotBusy;static bool IOLockTryLock(void*){return !snapshotBusy;}static void IOLockLock(void*){}static void IOLockUnlock(void*){}
static unsigned hardwareCalls,physicalLevel;static bool failNext;
static int ios6leo_hardware_backlight(uint32_t v){hardwareCalls++;physicalLevel=v?1:0;if(failNext){failNext=false;return -4;}return 0;}
struct IOS7LeoBacklight {LeoPowerObservation powerObservation={};void observe(LeoPowerObservation*);unsigned notes=0;void*hardwareLock=(void*)1;uint32_t appliedLevel=0;bool appliedKnown=false,requestedKnown=false,displayOn=true,physicalBlank=false;unsigned physicalRetries=0;unsigned levelRetries=0,levelRetryTicks=0;uint32_t requestedLevel=0;std::map<std::string,OSObject*>published;void setProperty(OSSymbol*k,OSObject*v){published[k->key]=v;}IOReturn setProperties(OSObject*);IOReturn setDisplayPower(uint32_t);void setProperty(const char*,unsigned,int){};};
''' + body+observation+r'''
static_assert(sizeof(LeoPowerObservation)==64,"power observation ABI");
int main(){LeoPowerObservation absent={};absent.version=1;ios6leo_backlight_observe(&absent);REQUIRE(absent.available==0&&hardwareCalls==0);IOS7LeoBacklight b;leoBacklightController=&b;OSNumber zero(0),half(512),max(1024),invalid(1025);OSDictionary d;d.values["backlight-level"]=&zero;REQUIRE(b.setProperties(&d)==0&&hardwareCalls==1&&physicalLevel==0);
 d.values["backlight-level"]=&half;failNext=true;REQUIRE(b.setProperties(&d)==kIOReturnIOError&&hardwareCalls==2&&physicalLevel==1);d.values["backlight-level"]=&zero;REQUIRE(b.setProperties(&d)==0&&hardwareCalls==3&&physicalLevel==0);
 d.values["backlight-level"]=&half;d.values["brightness"]=&zero;unsigned before=hardwareCalls;REQUIRE(b.setProperties(&d)==kIOReturnBadArgument&&hardwareCalls==before);
 d.values["backlight-level"]=&zero;d.values["brightness"]=&invalid;REQUIRE(b.setProperties(&d)==kIOReturnBadArgument&&hardwareCalls==before);
 d.values["backlight-level"]=&max;d.values["brightness"]=&max;REQUIRE(b.setProperties(&d)==0&&physicalLevel==1&&hardwareCalls==before+1);REQUIRE(b.setProperties(&d)==0&&hardwareCalls==before+1);
REQUIRE(b.setDisplayPower(0)==0&&physicalLevel==0);before=hardwareCalls;d.values["backlight-level"]=&half;d.values["brightness"]=&half;REQUIRE(b.setProperties(&d)==0&&physicalLevel==0&&hardwareCalls==before);REQUIRE(b.setDisplayPower(1)==0&&physicalLevel==1&&b.appliedLevel==512);
 REQUIRE(b.setDisplayPower(0)==0);failNext=true;REQUIRE(b.setDisplayPower(1)==kIOReturnIOError&&physicalLevel==1&&!b.appliedKnown);REQUIRE(b.setDisplayPower(0)==0&&physicalLevel==0);before=hardwareCalls;REQUIRE(b.setDisplayPower(2)==kIOReturnBadArgument&&hardwareCalls==before);
 LeoPowerObservation o={};o.version=1;b.observe(&o);REQUIRE(o.available==1&&o.power0_requests==3&&o.power1_requests==2&&o.power_invalid==1&&o.power_success==4);REQUIRE(o.hardware_attempts==9&&o.hardware_errors==2&&o.last_hardware_result==0&&o.last_hardware_level==0&&o.brightness_requests==6);REQUIRE(o.requested_level==512&&o.applied_level==0&&o.state_flags==3);before=hardwareCalls;snapshotBusy=true;o.available=0;ios6leo_backlight_observe(&o);REQUIRE(o.available==2&&hardwareCalls==before);snapshotBusy=false;IOS7LeoBacklight fresh;REQUIRE(fresh.setDisplayPower(1)==kIOReturnNotReady);fresh.observe(&o);REQUIRE(o.power1_requests==1&&o.power_not_ready==1&&o.hardware_attempts==0); puts("persistent backlight counters, error retention and nonblocking observation pass");return 0;}
'''
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'test.cpp').write_text(code);subprocess.run(['c++','-I',str(SOURCE.parent),'-std=c++11','-fsanitize=address,undefined',str(p/'test.cpp'),'-o',str(p/'test')],check=True);r=subprocess.run([str(p/'test')],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())
if __name__=='__main__':unittest.main()
