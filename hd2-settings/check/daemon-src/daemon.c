#include "policy.h"
#include "runtime_abi.h"
#define IP_CONFIG "/usr/sbin/ipconfig"
#define IP_CONFIG_BYTES 48352U
/* Exact original RUN43 rootfs member, not an arbitrary PATH executable. */
static const unsigned char ipconfig_sha256[32]={
 0x29,0x72,0xc4,0x73,0x5d,0x39,0x34,0xe2,0xb0,0x20,0x32,0x9c,0xb5,0xff,0x16,0x38,
 0x44,0x75,0x17,0xe6,0x93,0xba,0x14,0x05,0x60,0xd2,0xaf,0x9b,0x25,0x98,0x70,0xb9};
static unsigned char ipconfig_bytes[IP_CONFIG_BYTES+1];
static volatile int stopping;
static void stop_signal(int sig){(void)sig;stopping=1;}
static leo_bool keys_create(LeoDHCPKeys *k) {
 k->property=CFStringCreateWithCString(0,"NetworkConfiguration",LEO_CF_ASCII);
 k->version=CFStringCreateWithCString(0,"Version",LEO_CF_ASCII);
 k->ready=CFStringCreateWithCString(0,"Ready",LEO_CF_ASCII);
 k->qualified=CFStringCreateWithCString(0,"AssociationQualified",LEO_CF_ASCII);
 k->name=CFStringCreateWithCString(0,"InterfaceName",LEO_CF_ASCII);
 k->generation=CFStringCreateWithCString(0,"Generation",LEO_CF_ASCII);
 return k->property&&k->version&&k->ready&&k->qualified&&k->name&&k->generation;
}
static void keys_release(LeoDHCPKeys *k) {
 CFStringRef items[]={k->property,k->version,k->ready,k->qualified,k->name,k->generation};
 for(unsigned i=0;i<6;++i)if(items[i])CFRelease(items[i]);
}
static leo_bool read_configuration(const LeoDHCPKeys *keys,LeoDHCPConfiguration *out) {
 *out=(LeoDHCPConfiguration){0};
 CFMutableDictionaryRef match=IOServiceMatching("IOS6LeoWiFiController");
 if(!match)return 0;
 /* Matching consumes match. Each poll reacquires the actual service. */
 leo_u32 service=IOServiceGetMatchingService(0,match);if(!service)return 0;
 CFTypeRef property=IORegistryEntryCreateCFProperty(service,keys->property,0,0);
 IOObjectRelease(service);
 leo_bool result=leo_dhcp_parse(property,keys,out);
 if(property)CFRelease(property);
 return result;
}
static leo_bool ipconfig_intact(void) {
 LeoFILE *file=fopen(IP_CONFIG,"rb");if(!file)return 0;
 leo_size size=fread(ipconfig_bytes,1,sizeof(ipconfig_bytes),file);
 int bad=ferror(file);int closed=fclose(file);
 if(size!=IP_CONFIG_BYTES||bad||closed)return 0;
 unsigned char hash[32];if(!CC_SHA256(ipconfig_bytes,IP_CONFIG_BYTES,hash))return 0;
 unsigned diff=0;for(unsigned i=0;i<32;++i)diff|=hash[i]^ipconfig_sha256[i];return diff==0;
}
static leo_u64 seconds(const LeoTimebase *tb) {
 leo_u64 value=mach_absolute_time()/tb->denom;
 leo_u64 whole=value/1000000000ULL,rest=value%1000000000ULL;
 if(whole>(~(leo_u64)0)/tb->numer)return ~(leo_u64)0;
 whole*=tb->numer;rest=rest*tb->numer/1000000000ULL;
 return whole>(~(leo_u64)0)-rest?~(leo_u64)0:whole+rest;
}
static leo_u32 since(leo_u64 begin,const LeoTimebase *tb){return (leo_u32)((mach_absolute_time()-begin)*tb->numer/tb->denom/1000000ULL);}
leo_u32 leo_ms(void);
leo_u32 leo_ms(void){static LeoTimebase tb;if(!tb.denom)(void)mach_timebase_info(&tb);return tb.denom?since(0,&tb):0;}
typedef struct {int pid,phase;leo_u64 deadline;} Child;
static void child_cancel(Child *c,leo_u64 now) {
 if(c->pid>0&&!c->phase){(void)kill(c->pid,15);c->phase=1;c->deadline=now+2;}
}
static void child_poll(Child *c,LeoDHCPPolicy *policy,leo_u64 now) {
 if(c->pid<=0)return;
 int status=0;int result=waitpid(c->pid,&status,1); /* WNOHANG */
 if(result==c->pid||(result<0&&*__error()==10)){ /* ECHILD */
  leo_bool success=!c->phase&&result==c->pid&&(status&0x7f)==0&&((status>>8)&255)==0;
  syslog(5,"wifi-dhcp: request command finished interface=%s generation=%llu exited_zero=%u (lease unverified)",
   policy->child_target.name,policy->child_target.generation,(unsigned)success);
  c->pid=0;c->phase=0;leo_dhcp_child_finished(policy,now,success);return;
 }
 if(now>=c->deadline){
  if(!c->phase)child_cancel(c,now);
  else if(c->phase==1){(void)kill(c->pid,9);c->phase=2;}
 }
}
extern int leo_statusbar_tick(void);
extern void leo_clock_tick(int connected);
extern void leo_roots_install(void);
extern void leo_wallpaper_install(void), leo_wallpaper_tick(void);
extern void leo_save_tick(int last), leo_save_say(const char *, leo_u32, leo_u32);
extern void leo_switches_boot(void), leo_switches_tick(int last); /* switches.c */
extern void leo_plain_tick(void), leo_gps_tick(void);
extern void leo_helpers_tick(void), leo_helpers_stop(void);
extern leo_u32 notify_register_check(const char *,int *);
extern leo_u32 notify_set_state(int,leo_u64);
extern leo_u32 notify_check(int,int *);
/* the first check of a new registration always says yes */
static leo_bool renew_wanted(void) {
 static int token;static leo_bool ready;int posted=0;
 if(!ready){
  if(notify_register_check("org.htcleo.wifi.renew",&token))return 0;
  ready=1;(void)notify_check(token,&posted);(void)notify_set_state(token,1);return 0;
 }
 return !notify_check(token,&posted)&&posted;
}
int main(void) {
 LeoDHCPKeys keys={0};LeoTimebase tb={0};LeoDHCPPolicy policy={0};Child child={0};
 if(mach_timebase_info(&tb)||!tb.numer||!tb.denom||!keys_create(&keys)){
  keys_release(&keys);return 1;
 }
 (void)signal(15,stop_signal);(void)signal(2,stop_signal);
 leo_u64 begin=mach_absolute_time();
 leo_switches_boot();
 leo_u32 switched=since(begin,&tb);
 leo_wallpaper_install();
 leo_save_say("leo-daemon: ms until the switches were on, until all was back:",switched,since(begin,&tb));
 leo_roots_install();
 while(!stopping){
  leo_u64 now=seconds(&tb);child_poll(&child,&policy,now);
  LeoDHCPConfiguration config={0};(void)read_configuration(&keys,&config);
  if(renew_wanted())leo_dhcp_renew(&policy,now);
  enum LeoDHCPAction action=leo_dhcp_update(&policy,&config,now);
  if(action==LEO_DHCP_CANCEL)child_cancel(&child,now);
  else if(action==LEO_DHCP_SPAWN){
   int result=-1,pid=0;
   if(ipconfig_intact()){
    char *arguments[]={(char *)IP_CONFIG,(char *)"set",policy.child_target.name,(char *)"DHCP",0};
    char *environment[]={(char *)"PATH=/usr/bin:/bin:/usr/sbin:/sbin",(char *)"LANG=C",0};
    result=posix_spawn(&pid,IP_CONFIG,0,0,arguments,environment);
   }
   if(result||pid<=0){
    syslog(5,"wifi-dhcp: request not started interface=%s generation=%llu attempt=%u",
     policy.child_target.name,policy.child_target.generation,policy.attempts);
    leo_dhcp_child_finished(&policy,now,0);
   }else{
    child.pid=pid;child.phase=0;child.deadline=now+10;
    syslog(5,"wifi-dhcp: requesting DHCP interface=%s generation=%llu attempt=%u",
     policy.child_target.name,policy.child_target.generation,policy.attempts);
   }
  }
  leo_clock_tick(leo_statusbar_tick());
  leo_wallpaper_tick();
  leo_switches_tick(0);
  leo_plain_tick();
  leo_gps_tick();
  leo_save_tick(0);
  leo_helpers_tick();
  (void)sleep(1);
 }
 leo_switches_tick(1);
 leo_save_tick(1);
 leo_helpers_stop();
 /* Bounded shutdown of this daemon's own child; never spawn during shutdown. */
 leo_u64 end=seconds(&tb)+4;child_cancel(&child,seconds(&tb));
 while(child.pid>0&&seconds(&tb)<=end){child_poll(&child,&policy,seconds(&tb));if(child.pid>0)(void)sleep(1);}
 keys_release(&keys);return 0;
}
