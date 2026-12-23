from pathlib import Path
import subprocess,tempfile,unittest

ROOT=Path(__file__).resolve().parents[2]
D=ROOT/'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'

class BootArgsTests(unittest.TestCase):
 def test_exact_bounded_bytes_and_gate_evidence(self):
  self.assertTrue((D/'leo_bootargs_evidence.h').exists(),'bounded BOOTARGS capture is missing')
  source=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_bootargs_evidence.h"
int main(void){
 struct leo_bootargs_evidence e;
 char output[436],small[8]; unsigned char raw[256]; unsigned i;
 leo_bootargs_capture(&e,"-v leo_wifi_diag=1",1,1);
 assert(e.reached==1&&e.length==18&&e.truncated==0&&e.present==1&&e.value==1);
 assert(leo_bootargs_format(output,sizeof(output),0,&e)>0);
 assert(strstr(output,"REACHED=1 PRESENT=1 VALUE=1 LEN=18 TRUNCATED=0"));
 assert(strstr(output,"MODE=numeric-on"));
 assert(strstr(output,"OFFSET=0 HEX=2d76206c656f5f776966695f646961673d31\n"));
 assert(leo_bootargs_format(output,sizeof(output),1,&e)>0);
 assert(strstr(output,"OFFSET=128 HEX=\n"));
 leo_bootargs_capture(&e,"rel_path=XNU6",0,0);
 assert(e.reached==1&&e.present==0&&e.value==0&&e.length==13);
 leo_bootargs_capture(&e,"-v leo_wifi_diag=0",1,0); assert(e.present==1&&e.value==0);
 leo_bootargs_capture(&e,"x",1,-17);assert(leo_bootargs_format(output,sizeof(output),0,&e)>0);
 assert(strstr(output,"VALUE=-17"));
 {const char special[]={'\n','"','\\',(char)0xff,0};
  leo_bootargs_capture(&e,special,1,99);
  assert(leo_bootargs_format(output,sizeof(output),0,&e)>0);
  assert(strstr(output,"HEX=0a225cff\n"));for(i=0;output[i];i++)assert(output[i]=='\n'||(output[i]>=32&&output[i]<=126));
 }
 memset(raw,0xa5,sizeof(raw));leo_bootargs_capture(&e,(const char*)raw,0,0);
 assert(e.length==256&&e.truncated==1);
 assert(leo_bootargs_format(output,sizeof(output),1,&e)>0);
 assert(strstr(output,"LEN=256 TRUNCATED=1 OFFSET=128 HEX="));
 assert(strlen(output)<436);
 memset(raw,'z',sizeof(raw));raw[255]=0;leo_bootargs_capture(&e,(const char*)raw,0,0);
 assert(e.length==255&&e.truncated==0);
 memset(small,'Q',sizeof(small));assert(leo_bootargs_format(small,4,0,&e)<0);
 assert(small[4]=='Q'&&small[7]=='Q');
 assert(leo_bootargs_format(output,sizeof(output),2,&e)<0);
 assert(leo_bootargs_format(0,0,0,&e)<0);
 leo_bootargs_capture(&e,0,0,0);assert(e.reached==1&&e.length==0&&e.truncated==0);
 puts("bounded exact bootargs, sanitization and parsed opt-in evidence PASS");
}'''
  self.compile_run(source,'c')

 def test_reserved_logger_waits_and_emits_once(self):
  s=(D/'IOS7LeoSDLogger.cpp').read_text()
  marker='bool IOS7LeoSDLogger::observeBootArgs('
  self.assertTrue(marker in s,'reserved BOOTARGS logger integration is missing')
  a=s.index(marker);b=s.index('\n}\n',a)+3;body=s[a:b]
  source=r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_bootargs_evidence.h"
static bool captured;static struct leo_bootargs_evidence evidence;
extern "C" int ios6leo_bootargs_snapshot(struct leo_bootargs_evidence *out){if(!captured)return 0;*out=evidence;return 1;}
#define LEO_LOG_PAYLOAD 436
#define kIOReturnNoSpace -1
class IOS7LeoSDLogger{public:int result,loggerState;enum{Failed};unsigned records;bool fail;
 bool appendObservation(uint8_t*b,uint32_t n,uint8_t*){assert(n<436);assert(!memcmp(b,"BOOTARGS ",9));records++;return !fail;}
 bool observeBootArgs(bool&,uint8_t*,uint8_t[512]);
};
'''
  main=r'''
int main(){IOS7LeoSDLogger logger={};bool logged=false;uint8_t payload[436],sector[512];
 assert(logger.observeBootArgs(logged,payload,sector)&&!logged&&logger.records==0);
 leo_bootargs_capture(&evidence,"rel_path=XNU6",0,0);captured=true;
 assert(logger.observeBootArgs(logged,payload,sector)&&logged&&logger.records==2);
 assert(logger.observeBootArgs(logged,payload,sector)&&logger.records==2);
 logger.fail=true;logged=false;assert(!logger.observeBootArgs(logged,payload,sector)&&!logged);
}'''
  self.compile_run(source+body+main,'cpp')


 def test_native_publication_is_immutable_and_nonblocking(self):
  s=(D/'IOS6LeoWiFiDiagnostic.cpp').read_text()
  marker='static void captureBootArgs('
  self.assertTrue(marker in s,'bounded one-shot publication is missing')
  a=s.index(marker);b=s.index('class IOS6LeoWiFiDiagnostic:',a)
  source=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_bootargs_evidence.h"
typedef uint32_t UInt32;
static volatile UInt32 bootargsCaptureState;
static struct leo_bootargs_evidence bootargsEvidence;
static int OSCompareAndSwap(UInt32 old,UInt32 next,volatile UInt32 *p){return __sync_bool_compare_and_swap(p,old,next);}
static void OSMemoryBarrier(void){__sync_synchronize();}
"""
  main=r"""
int main(){leo_bootargs_evidence out={};
 assert(!ios6leo_bootargs_snapshot(&out));
 bootargsCaptureState=1;captureBootArgs("not-committed",1,1,LEO_WIFI_BOOT_NUMERIC_ON);assert(!ios6leo_bootargs_snapshot(&out));
 bootargsCaptureState=0;captureBootArgs("rel_path=XNU6",0,0,LEO_WIFI_BOOT_DEFAULT_OFF);assert(ios6leo_bootargs_snapshot(&out));
 assert(out.length==13&&out.present==0&&!memcmp(out.bytes,"rel_path=XNU6",13));
 captureBootArgs("replacement",1,1,LEO_WIFI_BOOT_NUMERIC_ON);assert(ios6leo_bootargs_snapshot(&out));
 assert(out.length==13&&out.present==0&&!memcmp(out.bytes,"rel_path=XNU6",13));
 assert(!ios6leo_bootargs_snapshot(0));
}
"""
  self.compile_run(source+s[a:b]+main,'cpp')


 def test_folder_gate_exact_and_numeric_precedence(self):
  self.assertTrue((D/'leo_wifi_boot_gate.h').exists(),'explicit MAGLDR Wi-Fi folder gate is missing')
  source=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_wifi_boot_gate.h"
int main(void){
 const char *off[]={"","XNU6","XNU6D","XNU6WW","XNU6W/","XNU6W/sub","sub/XNU6W","/XNU6W","XNU6W ","XNU6W\\sub","XNU6Wextra"};
 for(unsigned i=0;i<sizeof(off)/sizeof(off[0]);i++)assert(!leo_wifi_boot_enabled(leo_wifi_boot_mode(0,0,off[i],64)));
 assert(!leo_wifi_boot_enabled(leo_wifi_boot_mode(0,0,0,64)));
 assert(leo_wifi_boot_enabled(leo_wifi_boot_mode(0,0,"XNU6W",64)));
 assert(leo_wifi_boot_enabled(leo_wifi_boot_mode(0,0,"xNu6w",64)));
 assert(!strcmp(leo_wifi_boot_mode_name(leo_wifi_boot_mode(0,0,"XNU6W",64)),"folder-on"));
 assert(!strcmp(leo_wifi_boot_mode_name(leo_wifi_boot_mode(0,0,"XNU6D",64)),"default-off"));
 {const char truncated[5]={'X','N','U','6','W'};assert(!leo_wifi_boot_enabled(leo_wifi_boot_mode(0,0,truncated,sizeof(truncated))));}
 {const char unterminated[6]={'X','N','U','6','W','x'};assert(!leo_wifi_boot_enabled(leo_wifi_boot_mode(0,0,unterminated,sizeof(unterminated))));}
 for(int value=-2;value<4;value++){
  unsigned mode=leo_wifi_boot_mode(1,value,"XNU6W",64);
  assert(leo_wifi_boot_enabled(mode)==(value==1));
  assert(!strcmp(leo_wifi_boot_mode_name(mode),value==1?"numeric-on":"numeric-off"));
 }
 assert(leo_wifi_boot_enabled(leo_wifi_boot_mode(1,1,"XNU6D",64)));
 puts("explicit root folder, bounded match and numeric precedence PASS");
}
"""
  self.compile_run(source,'c')

 def test_native_registration_uses_real_parser_and_stays_before_radio(self):
  self.assertTrue((D/'leo_wifi_boot_gate.h').exists(),'explicit MAGLDR Wi-Fi folder gate is missing')
  s=(D/'IOS6LeoWiFiDiagnostic.cpp').read_text()
  a=s.index('static void captureBootArgs(');b=s.index('class IOS6LeoWiFiDiagnostic:',a)
  publication=s[a:b]
  a=s.index('void ios6leo_register_wifi_diagnostic(');registration=s[a:s.rindex('#endif')]
  parser=(ROOT/'xnu/pexpert/gen/bootargs.c').read_text()
  parser=parser[parser.index('static boolean_t isargsep'):parser.index('boolean_t \nPE_imgsrc_mount_supported')]
  source=r"""
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <new>
#include "leo_bootargs_evidence.h"
#include "leo_wifi_sdio.h"
typedef uint32_t UInt32;
typedef int boolean_t;
#define TRUE 1
#define FALSE 0
#define CONFIG_EMBEDDED 1
static char commandLine[256];static unsigned allocations,starts;
static char *PE_boot_args(void){return commandLine;}
static volatile UInt32 bootargsCaptureState;
static struct leo_bootargs_evidence bootargsEvidence;
static int OSCompareAndSwap(UInt32 old,UInt32 next,volatile UInt32 *p){return __sync_bool_compare_and_swap(p,old,next);}
static void OSMemoryBarrier(void){__sync_synchronize();}
class IOService{};
class IOS6LeoWiFiDiagnostic{public:
 static void *operator new(size_t size){allocations++;return ::operator new(size);}
 bool init(){return true;}bool attach(IOService*){return true;}
 bool start(IOService*){starts++;return true;}void registerService(){}
 void release(){delete this;}void detach(IOService*){}
};
static void publish(uint32_t,const leo_wifi_report*){assert(!"unexpected setup failure");}
static void IOLog(const char*,...){}
"""
  main=r"""
static void check(const char *args,bool enabled,int present,int value,const char *mode){
 strcpy(commandLine,args);allocations=starts=0;bootargsCaptureState=0;
 ios6leo_register_wifi_diagnostic(0);
 assert(allocations==(unsigned)enabled&&starts==(unsigned)enabled);
 leo_bootargs_evidence e;char text[436];assert(ios6leo_bootargs_snapshot(&e));
 assert(e.present==(unsigned)present&&e.value==value&&e.length==strlen(args));
 assert(!memcmp(e.bytes,args,e.length));assert(leo_bootargs_format(text,sizeof(text),0,&e)>0);
 assert(strstr(text,mode));
}
int main(){
 check("rel_path=XNU6D",false,0,0,"MODE=default-off");
 check("rel_path=XNU6",false,0,0,"MODE=default-off");
 check("rel_path=unknown",false,0,0,"MODE=default-off");
 check("",false,0,0,"MODE=default-off");
 check("rel_path=XNU6W",true,0,0,"MODE=folder-on");
 check("rel_path=xnu6w",true,0,0,"MODE=folder-on");
 check("rel_path=XNU6W leo_wifi_diag=0",false,1,0,"MODE=numeric-off");
 check("rel_path=XNU6W leo_wifi_diag=2",false,1,2,"MODE=numeric-off");
 check("rel_path=XNU6W leo_wifi_diag=-1",false,1,-1,"MODE=numeric-off");
 check("rel_path=XNU6D leo_wifi_diag=1",true,1,1,"MODE=numeric-on");
 check("rel_path=XNU6W/sub",false,0,0,"MODE=default-off");
 check("rel_path=XNU6WW",false,0,0,"MODE=default-off");
 check("rel_path=XNU6Wabcdefghijklmnopqrstuvwxyabcdefghijklmnopqrstuvwxyabcdefgh",false,0,0,"MODE=default-off");
 puts("real PE parser and native registration stop before allocation/start when off PASS");
}
"""
  self.compile_run(source+parser+publication+registration+main,'cpp')

 def compile_run(self,source,extension):
  with tempfile.TemporaryDirectory(prefix='hd2-bootargs-test-') as t:
   p=Path(t);file=p/('fixture.'+extension);file.write_text(source);out=p/'fixture'
   subprocess.run(['cc' if extension=='c' else 'c++','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-I'+str(D),str(file),'-o',str(out)],check=True)
   subprocess.run([str(out)],check=True)
if __name__=='__main__':unittest.main()
