/* Source-derived bus negotiation below the real production C driver.
 * Synthetic endpoint: no claim about electrical timing or current phone CIS.
 */
#define WIFI_RUNTIME_NO_MAIN
#include "runtime_fixture.c"
static unsigned profile_mode,changed_width,changed_rate,restored_width,restored_rate;
static unsigned profile_reads,profile_writes,at_firmware,profile_rollback;
static uint8_t advertised_speed=0x32,capabilities=0x02;
static uint32_t wanted_rate=7;
static unsigned first_core_reads;
static int profile_rpc(void *p,uint32_t cmd,uint32_t *a,uint32_t *b,uint32_t *status){
 if(cmd==58&&*a==66&&*b!=1U){
  assert(S.core_reads==9U);assert(!rt_ram_writes);changed_rate++;
  if(profile_mode==5){*status=4;return -4;}
  assert(*b==wanted_rate);
 }
 if(cmd==58&&*a==66&&*b==1U&&changed_rate){restored_rate++;if(profile_mode==13U)return -4;}
 return rpc(p,cmd,a,b,status);
}
static void profile_wr(void *p,unsigned off,uint32_t v){
 if(off==4U&&(v&(3U<<10))){assert(S.bus_if==0x82U);assert(!rt_ram_writes);assert(changed_rate);changed_width++;}
 if(off==4U&&!(v&(3U<<10))&&changed_width)restored_width++;
 if(off==0xcU&&(v&B(10))&&(v&63U)==52U){
  unsigned fn=(S.arg>>28)&7U;uint32_t addr=(S.arg>>9)&0x1ffffU;
  int write=(S.arg>>31)&1U;
  if(fn==0&&addr==7U){
   if(write){
    profile_writes++;
    if(profile_writes==1U){assert(S.core_reads==9U);assert((S.regs[4/4]&(3U<<10))==0);}
    else profile_rollback++;
    if(profile_mode==6&&profile_writes==1U){S.status=B(6)|B(23);S.resp=0x1100U;return;}
    if(profile_mode==9&&profile_writes>1U){S.status=B(6)|B(23);S.resp=0x1100U;return;}
   }else profile_reads++;
  }
 }
 rt_wr(p,off,v);
 if(off==0xcU&&(v&B(10))&&(v&63U)==52U){
  unsigned fn=(S.arg>>28)&7U;uint32_t addr=(S.arg>>9)&0x1ffffU;int write=(S.arg>>31)&1U;
  if(fn==0&&!write){
   if(addr==8U)S.resp=0x1000U|capabilities;
   if(addr==0x100bU)S.resp=0x1000U|advertised_speed;
   if((profile_mode==10U||profile_mode==11U)&&addr>=0x100cU&&addr<=0x1012U){
    static const uint8_t duplicate[]={0x22,4,0,64,0,0x32,0xff};
    S.resp=0x1000U|duplicate[addr-0x100cU];
   }
   if(addr==0x1006U&&profile_mode==3U)S.resp=0x10ffU;
   if(addr==7U&&profile_mode==7U&&profile_writes==1U)S.resp=0x1080U;
  }
 }
 if(off==0xcU&&(v&B(10))&&(v&63U)==53U&&rt_address<sizeof(ram)){
  if(!at_firmware){at_firmware=1;first_core_reads=S.core_reads;}
  assert(changed_width&&changed_rate&&S.clock_selector==wanted_rate);
 }
}
static uint32_t profile_rd(void *p,unsigned off){
 uint32_t v=rt_rd(p,off);
 if(profile_mode==12U&&off==4U&&(v&(3U<<10)))return v&~(3U<<10);
 return v;
}
int main(int argc,char **argv){
 assert(argc==2);runtime_setup();S.bus_if=0x80;
 io.write=profile_wr;io.rpc=profile_rpc;io.read=profile_rd;
 if(!strcmp(argv[1],"default")){
  assert(leo_wifi_probe(&io,&report)==0);assert(!changed_rate&&!changed_width&&!profile_writes);cleaned();return 0;
 }
 if(!strcmp(argv[1],"20mhz")){advertised_speed=0x2a;wanted_rate=6;}
 else if(!strcmp(argv[1],"cap25"))advertised_speed=0x5a;
 else if(!strcmp(argv[1],"15mhz")){advertised_speed=0x22;wanted_rate=5;}
 else if(!strcmp(argv[1],"low4bit"))capabilities=0xc2;
 else if(!strcmp(argv[1],"host-readback"))profile_mode=12;
 else if(!strcmp(argv[1],"clock-rollback"))profile_mode=13;
 else if(!strcmp(argv[1],"badrate")){advertised_speed=0x80;profile_mode=1;}
 else if(!strcmp(argv[1],"zerorate")){advertised_speed=0;profile_mode=2;}
 else if(!strcmp(argv[1],"missingrate"))profile_mode=3;
 else if(!strcmp(argv[1],"duplicate-invalid")){advertised_speed=0x80;profile_mode=10;}
 else if(!strcmp(argv[1],"duplicate-zero")){advertised_speed=0;profile_mode=11;}
 else if(!strcmp(argv[1],"low1bit")){capabilities=0x42;profile_mode=4;}
 else if(!strcmp(argv[1],"rpcfault"))profile_mode=5;
 else if(!strcmp(argv[1],"r5fault"))profile_mode=6;
 else if(!strcmp(argv[1],"readback"))profile_mode=7;
 else if(!strcmp(argv[1],"rollback")){rt_badread=1;profile_mode=8;}
 else if(!strcmp(argv[1],"rollbackfault")){rt_badread=1;profile_mode=9;}
 else assert(!strcmp(argv[1],"success"));
 int result=leo_wifi_download_probe(&io,&payload,&report);cleaned();
 if(profile_mode==10U||profile_mode==11U){assert(result==-8&&!changed_rate&&!changed_width&&!rt_ram_writes);return 0;}
 assert(result==0);
 if(profile_mode==13U){assert(report.runtime.result==0&&report.runtime.token_verified&&report.cleanup_result==-4&&restored_rate);return 0;}
 if(profile_mode){
  assert(report.runtime.result<0&&!report.runtime.token_verified);
  if(profile_mode<5U)assert(!changed_rate&&!changed_width&&!rt_ram_writes);
  if(profile_mode==5U)assert(report.runtime.result==-4&&!changed_width&&!rt_ram_writes);
  if(profile_mode==6U)assert(report.runtime.result==-8&&!changed_width&&!rt_ram_writes);
  if(profile_mode==7U)assert(report.runtime.result==-8&&!changed_width&&!rt_ram_writes);
  if(profile_mode==12U)assert(report.runtime.result==-8&&!rt_ram_writes&&restored_rate&&profile_rollback);
  if(profile_mode==8U)assert(report.runtime.result==-17&&profile_rollback&&restored_rate&&S.bus_if==0x80U);
  if(profile_mode==9U)assert(report.runtime.result==-17&&report.cleanup_result==-8);
 }else{
  assert(report.runtime.result==0&&report.runtime.token_verified);
  assert(changed_rate==1U&&changed_width==1U&&at_firmware&&first_core_reads==9U);
  assert(restored_rate&&restored_width&&profile_rollback&&S.bus_if==0x80U);
  assert(report.runtime.firmware_verified==sizeof(image)&&!memcmp(image,ram,sizeof(image)));
 }
 puts("real C source-derived runtime bus profile and independent error cleanup PASS");return 0;
}
