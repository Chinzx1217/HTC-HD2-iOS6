/* Synthetic topology/RAM/MAC inputs, never observations or a handset identity.
 * Expected literals are hand-derived from the pinned Linux layout/protocol. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_wifi_download.h"
static struct leo_wifi_report r;
static struct leo_wifi_download_layout p;
static const uint8_t mac[6]={2,0,0,0,0,1};
static const uint8_t vars[]="sromrev=3\0macaddr=02:00:00:00:00:01\0";
static void setup(void){
 static const uint32_t ids[5]={0x800,0x812,0x829,0x82a,0x80e};
 memset(&r,0,sizeof(r));memset(&p,0,sizeof(p));
 r.f1maxblock=64;r.stage=11;r.chipid=0x05034329;r.inventory_attempted=1;r.chip_revision=3;r.advertised_cores=5;r.core_count=5;
 r.ram_known=1;r.ram_coreinfo_valid=1;r.ram_coreinfo=0x91;r.ram_size=294912;
 for(unsigned i=0;i<5;i++){
  r.cores[i].id=ids[i];r.cores[i].valid=3;r.cores[i].base=0x18000000U+i*4096;
  r.cores[i].revision=i==0?20:3;
  r.cores[i].id_high=0x42430000U|(ids[i]<<4)|(i==0?0x1004U:3U);
  r.cores[i].tm_state_low=i==3?1:0x10000;
 }
}
static int plan(uint32_t fw,const uint8_t *v,uint32_t n,const uint8_t *m){return leo_wifi_download_plan(&r,fw,v,n,m,&p);}
static int normal(void){return plan(238296,vars,sizeof(vars),mac);}
static void layout(void){
 setup();assert(sizeof(vars)==37);assert(normal()==0);
 assert(p.firmware_size==238296&&p.nvram_size==37&&p.nvram_padded==40);
 assert(p.ram_size==294912&&p.nvram_address==0x47fd4&&p.token_address==0x47ffc);
 assert(p.length_token==0xfff5000aU);
 assert(plan(0x47fd4,vars,sizeof(vars),mac)==0); /* exact touching, no overlap */
 assert(plan(0x47fd8,vars,sizeof(vars),mac)<0);assert(!p.ram_size);
 setup();assert(plan(0,vars,sizeof(vars),mac)<0);
 setup();assert(plan(238295,vars,sizeof(vars),mac)<0);
 puts("checked firmware/NVRAM placement and complementary length token PASS");
}
static void readiness(void){
 setup();r.stage=0;assert(normal()<0);
 setup();r.cores[1].id=0x835;r.cores[1].id_high=0x42438353;assert(normal()<0);
 setup();r.inventory_result=-15;assert(normal()<0);
 setup();r.f1maxblock=0;assert(normal()<0);
 setup();r.f1maxblock=3;assert(normal()<0);
 setup();r.f1maxblock=2049;assert(normal()<0);
 setup();r.inventory_attempted=0;assert(normal()<0);
 setup();r.result=-8;assert(normal()<0);
 setup();r.cleanup_result=-4;assert(normal()<0);
 setup();r.ram_known=0;assert(normal()<0);
 setup();r.ram_coreinfo_valid=0;assert(normal()<0);
 setup();r.core_count=4;assert(normal()<0);
 setup();r.chipid=0x05034325;assert(normal()<0);
 setup();r.soc_type=1;assert(normal()<0);
 setup();r.cores[3].tm_state_low=0x10000;assert(normal()<0); /* ARM executing */
 setup();r.cores[3].valid=1;assert(normal()<0);
 setup();r.cores[4].id=0x812;r.cores[4].id_high=0x42438123;assert(normal()<0);
 setup();r.cores[4].id_high=0x123480e3;assert(normal()<0);
 setup();r.cores[4].base=r.cores[3].base;assert(normal()<0);
 setup();r.cores[0].revision=5;r.cores[0].id_high=0x42438005;assert(normal()<0);
 setup();r.ram_size=3;assert(normal()<0);
 setup();r.ram_size=0xffffffff;assert(normal()<0);
 setup();r.ram_size=0x18000004;assert(normal()<0);
 setup();assert(plan(0xffffffff,vars,sizeof(vars),mac)<0);
 setup();assert(leo_wifi_download_plan(0,1,vars,sizeof(vars),mac,&p)<0);
 setup();assert(leo_wifi_download_plan(&r,1,vars,sizeof(vars),mac,0)<0);
 puts("incomplete/foreign/down/unsafe report and arithmetic bounds PASS");
}
static void nvram(void){
 uint8_t b[2052],m[6];
 setup();assert(plan(4,0,sizeof(vars),mac)<0);assert(plan(4,vars,sizeof(vars),0)<0);
 assert(plan(4,vars,0,mac)<0);assert(plan(4,vars,sizeof(vars)-1,mac)<0);
 memcpy(m,mac,6);m[0]=1;assert(plan(4,vars,sizeof(vars),m)<0);
 memset(m,0,6);assert(plan(4,vars,sizeof(vars),m)<0);
 memset(m,255,6);assert(plan(4,vars,sizeof(vars),m)<0);
 memcpy(m,mac,6);m[5]=2;assert(plan(4,vars,sizeof(vars),m)<0);
 {const uint8_t placeholder[]={0,0x11,0x22,0x33,0x44,0x55};
  static const uint8_t v[]="macaddr=00:11:22:33:44:55\0";
  assert(plan(4,v,sizeof(v),placeholder)<0);}
 {static const uint8_t v[]="sromrev=3\0";assert(plan(4,v,sizeof(v),mac)<0);}
 {static const uint8_t v[]="macaddr=02:00:00:00:00:01\0macaddr=02:00:00:00:00:01\0";assert(plan(4,v,sizeof(v),mac)<0);}
 {static const uint8_t v[]="macaddr=02:00:00:00:00:0g\0";assert(plan(4,v,sizeof(v),mac)<0);}
 {static const uint8_t v[]="macaddr=02:00:00:00:00:01\nsromrev=3\0";assert(plan(4,v,sizeof(v),mac)<0);}
 {static const uint8_t v[]="macaddr=02:00:00:00:00:01\0\0sromrev=3\0";assert(plan(4,v,sizeof(v),mac)<0);}
 {static const uint8_t v[]="=bad\0macaddr=02:00:00:00:00:01\0";assert(plan(4,v,sizeof(v),mac)<0);}
 memset(b,'x',sizeof(b));assert(plan(4,b,2048,mac)<0);
 /* Maximum accepted canonical size below the pinned 2048-byte MEMBLOCK. */
 memcpy(b,vars,sizeof(vars)-1);b[sizeof(vars)-1]='a';b[sizeof(vars)]='=';
 memset(b+sizeof(vars)+1,'x',2045-sizeof(vars)-1);b[2045]=0;b[2046]=0;
 assert(plan(4,b,2047,mac)==0&&p.nvram_padded==2048);
 puts("canonical NVRAM, strict MAC equality, placeholder and malformed input bounds PASS");
}
static void segments(void){
 struct leo_wifi_download_span s;uint32_t at,total,spans;
 setup();assert(normal()==0);
 assert(leo_wifi_download_segment(&p,LEO_WIFI_DOWNLOAD_FIRMWARE,0,&s)==1);
 assert(s.address==0&&s.length==64&&s.window==0&&s.cmd53_argument==0x95000040U);
 assert(leo_wifi_download_segment(&p,LEO_WIFI_DOWNLOAD_FIRMWARE,0x7ff0,&s)==1);
 assert(s.address==0x7ff0&&s.length==16&&s.window==0&&s.cmd53_argument==0x95ffe010U);
 assert(leo_wifi_download_segment(&p,LEO_WIFI_DOWNLOAD_FIRMWARE,0x8000,&s)==1);
 assert(s.length==64&&s.window==0x8000&&s.cmd53_argument==0x95000040U);
 assert(leo_wifi_download_segment(&p,LEO_WIFI_DOWNLOAD_FIRMWARE,238292,&s)==1&&s.length==4);
 assert(leo_wifi_download_segment(&p,LEO_WIFI_DOWNLOAD_FIRMWARE,238296,&s)==0);
 assert(leo_wifi_download_segment(&p,LEO_WIFI_DOWNLOAD_FIRMWARE,238300,&s)<0);
 assert(leo_wifi_download_segment(&p,LEO_WIFI_DOWNLOAD_NVRAM,0,&s)==1);
 assert(s.address==0x47fd4&&s.length==40&&s.window==0x40000&&s.cmd53_argument==0x95ffa828U);
 assert(leo_wifi_download_segment(&p,LEO_WIFI_DOWNLOAD_TOKEN,0,&s)==1);
 assert(s.address==0x47ffc&&s.length==4&&s.cmd53_argument==0x95fff804U);
 for(unsigned region=1;region<=3;region++){
  at=0;total=0;spans=0;
  while(leo_wifi_download_segment(&p,region,at,&s)>0){
   assert(s.length&&s.length<=64&&!(s.length&3U)&&((s.address&0x7fff)+s.length)<=0x8000);
   assert(s.address<p.ram_size&&s.address+s.length<=p.ram_size);
   assert(((s.cmd53_argument>>28)&7)==1&&(s.cmd53_argument&(1U<<31)));
   assert(!(s.cmd53_argument&(1U<<27))&&(s.cmd53_argument&(1U<<26)));
   assert(((s.cmd53_argument>>9)&0x1ffff)==((s.address&0x7fff)|0x8000U));
   assert((s.cmd53_argument&511)==s.length);
   at+=s.length;total+=s.length;assert(++spans<4000);
  }
  assert(total==(region==1?238296U:(region==2?40U:4U)));
 }
 assert(leo_wifi_download_segment(&p,1,1,&s)<0);
 setup();r.f1maxblock=2048;assert(normal()==0);assert(leo_wifi_download_segment(&p,1,0,&s)==1&&s.length==508&&s.cmd53_argument==0x950001fcU);
 setup();r.f1maxblock=63;assert(normal()==0);assert(leo_wifi_download_segment(&p,1,0,&s)==1&&s.length==60);
 p.nvram_address=0x18000000;assert(leo_wifi_download_segment(&p,1,0,&s)<0);
 setup();assert(normal()==0);p.length_token^=1;assert(leo_wifi_download_segment(&p,3,0,&s)<0);
 setup();assert(normal()==0);assert(leo_wifi_download_segment(&p,0,0,&s)<0);
 assert(leo_wifi_download_segment(0,1,0,&s)<0);assert(leo_wifi_download_segment(&p,1,0,0)<0);
 puts("finite F1 CMD53 byte-mode spans, 32KiB windows and no register targets PASS");
}
int main(int argc,char **argv){assert(argc==2);
 if(!strcmp(argv[1],"layout"))layout();else if(!strcmp(argv[1],"readiness"))readiness();else if(!strcmp(argv[1],"nvram"))nvram();else {assert(!strcmp(argv[1],"segments"));segments();}return 0;
}
