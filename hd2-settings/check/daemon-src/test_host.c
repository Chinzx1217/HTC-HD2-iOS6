#include <assert.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#define main daemon_main
#define posix_spawn mock_posix_spawn
#define waitpid mock_waitpid
#define kill mock_kill
#define sleep mock_sleep
#define signal mock_signal
#define syslog mock_syslog
#define __error mock_error
#define mach_absolute_time mock_mach_absolute_time
#define mach_timebase_info mock_mach_timebase_info
#define fopen mock_fopen
#define fread mock_fread
#define ferror mock_ferror
#define fclose mock_fclose
#define CC_SHA256 mock_CC_SHA256
#include "policy.c"
#include "daemon.c"
#undef main

enum {DICT=1,STRING=2,NUMBER=3,BOOLEAN=4};
typedef struct Ref {int kind,floating;leo_i64 number;const char *text;CFIndex length;struct Ref *fields[5];} Ref;
static const char *key_names[]={"NetworkConfiguration","Version","Ready","AssociationQualified","InterfaceName","Generation"};
static Ref key_refs[6];
static Ref v={.kind=NUMBER,.number=1},yes={.kind=BOOLEAN,.number=1},no={.kind=BOOLEAN},gen={.kind=NUMBER,.number=1};
static Ref name0={.kind=STRING,.text="en0",.length=3},name1={.kind=STRING,.text="en1",.length=3};
static Ref dictionary={.kind=DICT},matching={.kind=DICT};
static unsigned scenario,fake_now,stop_at,spawns,hashes,opens,property_reads,killsTerm,killsKill,key_failure;
static int active_pid,killed_status,spawned_at,fake_errno,kill_exited_zero;
static unsigned spawn_times[16];static char spawn_names[16][5],log_text[32768];static unsigned log_used;
static LeoSignalHandler term_handler;
static void reset_dictionary(void){v.number=1;v.floating=0;gen.number=1;gen.floating=0;dictionary.fields[0]=&v;
 dictionary.fields[1]=&yes;dictionary.fields[2]=&yes;dictionary.fields[3]=&name0;dictionary.fields[4]=&gen;}
CFTypeID CFGetTypeID(CFTypeRef p){assert(p);return (CFTypeID)((const Ref*)p)->kind;}
CFTypeID CFDictionaryGetTypeID(void){return DICT;}CFTypeID CFStringGetTypeID(void){return STRING;}
CFTypeID CFBooleanGetTypeID(void){return BOOLEAN;}CFTypeID CFNumberGetTypeID(void){return NUMBER;}
const void *CFDictionaryGetValue(CFDictionaryRef p,const void *key){
 assert(((const Ref*)p)->kind==DICT);const char*n=((const Ref*)key)->text;
 for(unsigned i=1;i<6;++i)if(!strcmp(n,key_names[i]))return ((const Ref*)p)->fields[i-1];assert(0);return 0;}
leo_bool CFBooleanGetValue(CFBooleanRef p){assert(((const Ref*)p)->kind==BOOLEAN);return ((const Ref*)p)->number!=0;}
leo_bool CFNumberIsFloatType(CFNumberRef p){assert(((const Ref*)p)->kind==NUMBER);return ((const Ref*)p)->floating!=0;}
leo_bool CFNumberGetValue(CFNumberRef p,int type,void*out){assert(type==LEO_CF_SINT64);*(leo_i64*)out=((const Ref*)p)->number;return 1;}
CFStringRef CFStringCreateWithCString(CFAllocatorRef allocator,const char*s,leo_u32 encoding){
 assert(!allocator&&encoding==LEO_CF_ASCII);if(key_failure)return 0;
 for(unsigned i=0;i<6;++i)if(!strcmp(s,key_names[i])){key_refs[i].kind=STRING;key_refs[i].text=key_names[i];key_refs[i].length=strlen(s);return &key_refs[i];}assert(0);return 0;}
CFIndex CFStringGetLength(CFStringRef p){return ((const Ref*)p)->length;}
leo_bool CFStringGetCString(CFStringRef p,char*out,CFIndex cap,leo_u32 encoding){
 const Ref*r=p;assert(r->kind==STRING&&encoding==LEO_CF_ASCII);
 if(r->length+1>cap)return 0;for(CFIndex i=0;i<r->length;++i)if((unsigned char)r->text[i]>=128)return 0;
 memcpy(out,r->text,(size_t)r->length);out[r->length]=0;return 1;}
void CFRelease(CFTypeRef p){assert(p);}
CFMutableDictionaryRef IOServiceMatching(const char*name){assert(!strcmp(name,"IOS6LeoWiFiController"));return &matching;}
leo_u32 IOServiceGetMatchingService(leo_u32 port,CFDictionaryRef match){assert(!port&&match==&matching);return scenario==10?0:42;}
CFTypeRef IORegistryEntryCreateCFProperty(leo_u32 service,CFStringRef key,CFAllocatorRef allocator,leo_u32 opts){
 assert(service==42&&!strcmp(((const Ref*)key)->text,"NetworkConfiguration")&&!allocator&&!opts);++property_reads;reset_dictionary();
 if(scenario==0)dictionary.fields[1]=&no;
 if(scenario==4&&fake_now>=3){gen.number=2;dictionary.fields[3]=&name1;}
 if(scenario==5){if(fake_now>=2&&fake_now<4)dictionary.fields[2]=&no;if(fake_now>=4)gen.number=2;}
 if(scenario==11&&fake_now>=3)gen.number=2;
 if(scenario==12&&fake_now>=2&&fake_now<4)dictionary.fields[2]=&no;
 if(scenario==13&&fake_now>=3)dictionary.fields[3]=&name1;
 if(scenario==6)dictionary.fields[1]=&name0;
 if(scenario==7){static Ref bad={.kind=STRING,.text="en0;evil",.length=8};dictionary.fields[3]=&bad;}
 return &dictionary;}
int IOObjectRelease(leo_u32 service){assert(service==42);return 0;}
int mock_posix_spawn(int *pid,const char*path,const void*actions,const void*attrs,char*const args[],char*const env[]){
 assert(!strcmp(path,IP_CONFIG)&&!actions&&!attrs&&args&&env);
 assert(!strcmp(args[0],IP_CONFIG)&&!strcmp(args[1],"set")&&leo_dhcp_name_valid(args[2])&&!strcmp(args[3],"DHCP")&&!args[4]);
 assert(!strcmp(env[0],"PATH=/usr/bin:/bin:/usr/sbin:/sbin")&&!strcmp(env[1],"LANG=C")&&!env[2]);
 assert(!active_pid&&spawns<16);spawn_times[spawns]=fake_now;strcpy(spawn_names[spawns],args[2]);++spawns;
 if((scenario==2&&spawns<=2)||scenario==3)return 5;
 active_pid=100+(int)spawns;*pid=active_pid;spawned_at=(int)fake_now;killed_status=0;return 0;}
int mock_waitpid(int pid,int*status,int options){
 assert(options==1&&pid==active_pid);if(kill_exited_zero){*status=0;kill_exited_zero=0;active_pid=0;return pid;}if(killed_status){*status=killed_status;active_pid=0;return pid;}
 if(scenario==9||scenario==5||scenario==14)return 0;
 if(fake_now>(unsigned)spawned_at){*status=scenario==15?(1<<8):0;active_pid=0;return pid;}return 0;}
int mock_kill(int pid,int sig){assert(pid==active_pid);if(sig==15){++killsTerm;if(scenario==14)kill_exited_zero=1;else if(scenario!=9)killed_status=15;}
 else{assert(sig==9);++killsKill;killed_status=9;}return 0;}
unsigned mock_sleep(unsigned seconds_count){assert(seconds_count==1);++fake_now;if(fake_now>=stop_at&&term_handler)term_handler(15);return 0;}
LeoSignalHandler mock_signal(int sig,LeoSignalHandler handler){assert(sig==15||sig==2);if(sig==15)term_handler=handler;return 0;}
void mock_syslog(int priority,const char*format,...){
 assert(priority==5);va_list ap;va_start(ap,format);int n=vsnprintf(log_text+log_used,sizeof(log_text)-log_used,format,ap);va_end(ap);
 assert(n>=0&&(unsigned)n<sizeof(log_text)-log_used);log_used+=(unsigned)n;log_text[log_used++]='\n';log_text[log_used]=0;}
int *mock_error(void){return &fake_errno;}
leo_u64 mock_mach_absolute_time(void){return (leo_u64)fake_now*1000000000ULL;}
int mock_mach_timebase_info(LeoTimebase *tb){tb->numer=tb->denom=1;return 0;}
LeoFILE *mock_fopen(const char*path,const char*mode){assert(!strcmp(path,IP_CONFIG)&&!strcmp(mode,"rb"));++opens;return (LeoFILE*)1;}
leo_size mock_fread(void*out,leo_size unit,leo_size n,LeoFILE*file){assert(unit==1&&n==48353&&file==(LeoFILE*)1);memset(out,0,48352);return 48352;}
int mock_ferror(LeoFILE*file){assert(file==(LeoFILE*)1);return 0;}
int mock_fclose(LeoFILE*file){assert(file==(LeoFILE*)1);return 0;}
unsigned char *mock_CC_SHA256(const void*data,leo_u32 n,unsigned char*out){assert(data==ipconfig_bytes&&n==48352);++hashes;
 memcpy(out,ipconfig_sha256,32);if(scenario==8)out[0]^=1;return out;}
static void run(unsigned which,unsigned duration){
 scenario=which;fake_now=spawns=hashes=opens=property_reads=killsTerm=killsKill=log_used=0;
 stop_at=duration;active_pid=killed_status=spawned_at=fake_errno=kill_exited_zero=0;stopping=0;term_handler=0;log_text[0]=0;
 assert(daemon_main()==0);assert(!active_pid);assert(!strstr(log_text,"PMK")&&!strstr(log_text,"SSID")&&!strstr(log_text,"password"));
}
int main(void){
 LeoDHCPKeys keys={0};assert(keys_create(&keys));LeoDHCPConfiguration cfg;
 const char*names[]={"en0","en9","en10","en15","en","en00","en16","en99","en-1","en0;evil","en1\n",""};
 for(unsigned i=0;i<12;++i)assert(leo_dhcp_name_valid(names[i])==(i<4));
 unsigned typed=0;
 for(unsigned i=0;i<17;++i){reset_dictionary();Ref bad={.kind=STRING,.text="x",.length=1};Ref embedded={.kind=STRING,.text="en0\0",.length=4};
  CFTypeRef property=&dictionary;
  switch(i){
   case 0:property=0;break;case 1:property=&yes;break;case 2:dictionary.fields[0]=0;break;
   case 3:dictionary.fields[0]=&yes;break;case 4:v.number=2;break;case 5:v.floating=1;break;
   case 6:dictionary.fields[1]=&bad;break;case 7:dictionary.fields[2]=&bad;break;
   case 8:dictionary.fields[3]=&yes;break;case 9:dictionary.fields[3]=&bad;break;
   case 10:dictionary.fields[3]=&embedded;break;case 11:dictionary.fields[4]=0;break;
   case 12:dictionary.fields[4]=&yes;break;case 13:gen.number=-1;break;case 14:gen.number=0;break;
   case 15:gen.floating=1;break;case 16:dictionary.fields[2]=0;break;
  }
  memset(&cfg,0xff,sizeof(cfg));assert(!leo_dhcp_parse(property,&keys,&cfg)&&!cfg.eligible);++typed;
 }
 reset_dictionary();assert(leo_dhcp_parse(&dictionary,&keys,&cfg)&&cfg.eligible);
 dictionary.fields[1]=&no;assert(leo_dhcp_parse(&dictionary,&keys,&cfg)&&!cfg.eligible);
 dictionary.fields[1]=&yes;dictionary.fields[2]=&no;assert(leo_dhcp_parse(&dictionary,&keys,&cfg)&&!cfg.eligible);
 run(0,20);assert(spawns==0);
 run(1,40);assert(spawns==1&&strstr(log_text,"lease unverified"));
 run(2,30);assert(spawns==3&&spawn_times[0]==0&&spawn_times[1]==2&&spawn_times[2]==6);
 run(3,80);assert(spawns==5&&spawn_times[3]==14&&spawn_times[4]==30);
 run(4,12);assert(spawns==2&&spawn_times[1]==3&&!strcmp(spawn_names[1],"en1"));
 run(5,6);assert(spawns==2&&spawn_times[1]==4&&killsTerm>=1);
 run(6,12);assert(!spawns);run(7,12);assert(!spawns);
 run(8,80);assert(!spawns&&hashes==5&&opens==5);
 run(9,16);assert(spawns==2&&killsTerm>=2&&killsKill>=1);
 run(10,12);assert(!spawns&&!property_reads);
 run(11,12);assert(spawns==2&&spawn_times[1]==3&&!strcmp(spawn_names[1],"en0"));
 run(12,12);assert(spawns==2&&spawn_times[1]==4);
 run(13,12);assert(spawns==2&&spawn_times[1]==3&&!strcmp(spawn_names[1],"en1"));
 run(14,15);assert(spawns==2&&spawn_times[1]==13);
 run(15,60);assert(spawns==5&&spawn_times[1]==3&&spawn_times[4]==34);
 key_failure=1;stopping=0;spawns=0;assert(daemon_main()==1&&!spawns);key_failure=0;
 keys_release(&keys);
 printf("PASS %u typed-invalid cases, 12 name cases, 17 actual daemon flows; no real process, IORegistry or filesystem access\n",typed);
 return 0;
}
