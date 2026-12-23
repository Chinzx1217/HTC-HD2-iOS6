"""RUN34 (Claude): failed nonzero brightness is retried from the button tick.

Exercises the real IOS7LeoBacklight methods and the real microP step table:
the boot request failing before the microP bus owner is ready must not leave
the loader brightness on screen until the next wake.
"""
from pathlib import Path
import re,subprocess,tempfile,unittest
DIR=Path(__file__).resolve().parents[3]/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
SOURCE=DIR/'IOS7LeoBacklight.cpp'
class BacklightLevelRetryTests(unittest.TestCase):
 def test_failed_level_is_retried_bounded_and_cancelled_by_off(self):
  text=SOURCE.read_text()
  a=text.index('IOReturn IOS7LeoBacklight::setProperties');b=text.index('IOReturn IOS7LeoBacklight::newUserClient',a)
  c=text.index('void IOS7LeoBacklight::retryPhysicalBlank');d=text.index('void IOS7LeoBacklight::observe',c)
  body=text[a:b]+text[c:d]
  code=r'''
#include <stdint.h>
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
static void IOLockLock(void*){}static void IOLockUnlock(void*){}static bool IOLockTryLock(void*){return true;}
static unsigned calls,failures;static uint32_t lastLevel,shown=777;
static int ios6leo_hardware_backlight(uint32_t v){calls++;lastLevel=v;if(failures){failures--;return -4;}shown=v;return 0;}
''' + r'''
struct IOS7LeoBacklight {LeoPowerObservation powerObservation={};unsigned notes=0;void*hardwareLock=(void*)1;uint32_t appliedLevel=0,requestedLevel=0;bool appliedKnown=false,requestedKnown=false,displayOn=true,physicalBlank=false;unsigned physicalRetries=0;unsigned levelRetries=0,levelRetryTicks=0;std::map<std::string,OSObject*>published;void setProperty(OSSymbol*k,OSObject*v){published[k->key]=v;}void setProperty(const char*,unsigned,int){}IOReturn setProperties(OSObject*);IOReturn setDisplayPower(uint32_t);void retryPhysicalBlank();};
''' + body + r'''
static void ticks(IOS7LeoBacklight&b,unsigned n){while(n--)b.retryPhysicalBlank();}
int main(){
 /* Boot: first native level fails (bus owner not ready). Loader light remains. */
 {IOS7LeoBacklight b;OSNumber half(512);OSDictionary d;d.values["backlight-level"]=&half;d.values["brightness"]=&half;
  failures=1;REQUIRE(b.setProperties(&d)==kIOReturnIOError&&shown==777&&calls==1);
  REQUIRE(b.levelRetries==LEO_LEVEL_RETRIES);
  ticks(b,LEO_LEVEL_RETRY_TICKS-1);REQUIRE(calls==1);            /* paced, no burst */
  failures=1;ticks(b,1);REQUIRE(calls==2&&lastLevel==512&&shown==777);/* retry failed again */
  ticks(b,LEO_LEVEL_RETRY_TICKS);REQUIRE(calls==3&&shown==512&&b.appliedKnown&&b.appliedLevel==512&&b.levelRetries==0);
  ticks(b,LEO_LEVEL_RETRY_TICKS*4);REQUIRE(calls==3);}               /* nothing after success */
 /* Bounded: a permanently failing bus stops after LEO_LEVEL_RETRIES attempts. */
 {calls=0;shown=777;IOS7LeoBacklight b;OSNumber half(512);OSDictionary d;d.values["backlight-level"]=&half;
  failures=1000;REQUIRE(b.setProperties(&d)==kIOReturnIOError);
  ticks(b,LEO_LEVEL_RETRY_TICKS*(LEO_LEVEL_RETRIES+10));REQUIRE(calls==1+LEO_LEVEL_RETRIES&&b.levelRetries==0&&shown==777);failures=0;}
 /* Native off while retrying cancels: a retry must never relight the panel. */
 {calls=0;shown=777;IOS7LeoBacklight b;OSNumber half(512),zero(0);OSDictionary d;d.values["backlight-level"]=&half;
  failures=1;REQUIRE(b.setProperties(&d)==kIOReturnIOError);
  d.values["backlight-level"]=&zero;REQUIRE(b.setProperties(&d)==0&&shown==0);
  unsigned before=calls;ticks(b,LEO_LEVEL_RETRY_TICKS*3);REQUIRE(calls==before&&shown==0&&b.levelRetries==0);}
 /* Display power off and the physical key blank also cancel. */
 {calls=0;shown=777;IOS7LeoBacklight b;OSNumber half(512);OSDictionary d;d.values["backlight-level"]=&half;
  failures=1;REQUIRE(b.setProperties(&d)==kIOReturnIOError);REQUIRE(b.setDisplayPower(0)==0&&shown==0);
  unsigned before=calls;ticks(b,LEO_LEVEL_RETRY_TICKS*3);REQUIRE(calls==before&&shown==0);}
 {calls=0;shown=777;IOS7LeoBacklight b;OSNumber half(512);OSDictionary d;d.values["backlight-level"]=&half;
  failures=1;REQUIRE(b.setProperties(&d)==kIOReturnIOError);b.physicalBlank=true;
  unsigned before=calls;ticks(b,LEO_LEVEL_RETRY_TICKS*3);REQUIRE(calls==before&&b.levelRetries==0);}
 /* Failed native wake (setDisplayPower 1) is retried too. */
 {calls=0;shown=777;IOS7LeoBacklight b;OSNumber half(512);OSDictionary d;d.values["backlight-level"]=&half;
  REQUIRE(b.setProperties(&d)==0&&shown==512);REQUIRE(b.setDisplayPower(0)==0&&shown==0);
  failures=1;REQUIRE(b.setDisplayPower(1)==kIOReturnIOError&&shown==0);
  ticks(b,LEO_LEVEL_RETRY_TICKS);REQUIRE(shown==512&&b.appliedLevel==512);}
 puts("failed brightness retried, paced, bounded, cancelled by native or key off");return 0;}
'''
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'test.cpp').write_text(code);subprocess.run(['c++','-I',str(DIR),'-std=c++11','-fsanitize=address,undefined',str(p/'test.cpp'),'-o',str(p/'test')],check=True);r=subprocess.run([str(p/'test')],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())

 def test_perceptual_step_table(self):
  code=r'''
#include <stdio.h>
#include <math.h>
#include "IOS6LeoBacklightProtocol.h"
int main(){uint32_t prev=0;
 for(uint32_t l=1;l<=1024;l++){uint32_t s=leo_backlight_step(l);if(s<prev||s>9)return 1;prev=s;
  uint32_t want=(uint32_t)floor(9.0*sqrt(l/1024.0)+0.5);if(s!=want){fprintf(stderr,"l=%u s=%u want=%u\n",l,s,want);return 2;}}
 if(leo_backlight_step(512)!=6||leo_backlight_step(1024)!=9||leo_backlight_step(1)!=0)return 3;
 puts("perceptual step table monotonic, exact round(9*sqrt) for 1..1024, 512->6");return 0;}
'''
  with tempfile.TemporaryDirectory() as tmp:
   p=Path(tmp);(p/'t.c').write_text(code);subprocess.run(['cc','-I',str(DIR),'-fsanitize=address,undefined',str(p/'t.c'),'-o',str(p/'t'),'-lm'],check=True);r=subprocess.run([str(p/'t')],capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr);print(r.stdout.strip())
if __name__=='__main__':unittest.main()
