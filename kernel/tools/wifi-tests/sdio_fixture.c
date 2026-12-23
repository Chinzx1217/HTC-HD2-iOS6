#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "leo_wifi_sdio.h"
#define B(n) (1U<<(n))
struct sim {uint64_t ns,lastwrite;uint32_t regs[64],arg,status,resp,data,left,gate;unsigned n5,n52,n53,rpcs,shutdowns,core_reads,raminfo_reads,ramstate_reads;int extended,mode,bridge;unsigned bridge_reads,child_reads;int power,reset,absent,r4crc,r5bad,cisbad,unterminated,wrongvendor,badocr,badnegotiated,badf1,spacing,blockcheck,notready,shortdata,stalled,rpcfail,cleanerror;uint8_t ioen,clk,win[3],bus_if;uint32_t clock_selector;};
static struct sim S;
/* Synthetic nine-core topology with the observed physical CHIPID. Core order
 * is a hostile test fixture, not a claim about the phone's unobserved map. */
static uint32_t backplane(uint32_t a){
 static const uint32_t ids[9]={0x800,0x812,0x829,0x80e,0x82a,0x820,0x817,0x818,0x834};
 static const uint32_t five[5]={0x800,0x829,0x82a,0x80e,0x812};
 if(a==0x18000000){if(S.mode==6)return 0x19934329;if(S.mode==7)return 0x0a934329;return S.extended?0x09934329:0x05034329;}
 /* RUN28 handset first6 registers reproduced exactly. The remaining three
  * child IDs are synthetic test data, not measured device topology. */
 if(S.bridge>=15){
  static const uint32_t root[5]={0x4243900d,0x42439124,0x424382a0,0x424380e4,0x42438301};
  static const uint32_t child[4]={0x42438301,0x42438293,0x42438203,0x42438343};
  unsigned off=a&0xfffU;
  if(a>=0x18010000U&&a<0x18014000U){
   unsigned n=(a-0x18010000U)/0x1000U;S.child_reads++;
   if(off==0xffcU)return child[n];
   if(off==0xf98U)return n?0x10000U:0x40000U;
   assert(n==0);
   if(off==0xf70U)return S.bridge==16?0x18010001U:(S.bridge==17?0x18003001U:(S.bridge==20?0x19000001U:0x18000cc2U));
   if(off==0xf9cU)return S.bridge==18?0U:(S.bridge==19?0xf0000U:0x50000U);
   assert(!"unexpected reciprocal child register");
  }
  assert(a>=0x18000000U&&a<0x18005000U);unsigned n=(a-0x18000000U)/0x1000U;
  if(off==0xffcU)return root[n];
  if(off==0xf98U)return n==0?0x10000U:(n==4?0:1U);
  assert(n==4);S.bridge_reads++;
  if(off==0xf70U)return 0x18010078U;
  if(off==0xf9cU)return 0x40000U;
  assert(!"unexpected reciprocal root register");
 }
 if(S.bridge){
  static const uint32_t observed[6]={0x4243900d,0x42439124,0x424382a0,0x424380e4,0x42438301,0x42438173};
  unsigned off=a&0xfffU;
  if(a>=0x18010000U&&a<0x18013000U){
   unsigned n=(a-0x18010000U)/0x1000U;S.child_reads++;
   if(off==0xffcU)return S.bridge==14?0x12348293U:(S.bridge==7?0x42438301U:(n==0?0x42438293U:(n==1?0x42438203U:0x42438343U)));
   if(off==0xf98U)return 0x10000U;
   if(off==0xf70U)return 0x18020001U;
   if(off==0xf9cU)return 0x10000U;
   assert(!"unexpected child register");
  }
  assert(a>=0x18000000U&&a<0x18006000U);unsigned n=(a-0x18000000U)/0x1000U;
  if(off==0xffcU)return observed[n];
  if(off==0xf98U)return n==0?0x10000U:1U;
  assert(n==4);S.bridge_reads++;
  if(off==0xf70U){
   if(S.bridge==2)return 0x19010001U;
   if(S.bridge==3)return 0x180ff001U;
   if(S.bridge==4)return 0x18000001U;
   if(S.bridge==8)return 0x18003001U;
   return 0x18010001U;
  }
  if(off==0xf9cU)return S.bridge==5?0U:(S.bridge==6?0xf0000U:0x30000U);
  assert(!"unexpected bridge register");
 }
 assert(a>=0x18000000&&a<0x18009000);unsigned i=(a-0x18000000)/0x1000,off=a&0xfff;
 assert(i<(S.extended?9U:5U));
 if(off==0xffc){uint32_t id=S.extended?ids[i]:five[i];S.core_reads++;
  if(S.mode==2&&i==1)id=0x830;if(S.mode==4&&i==4)id=0x834;if(S.mode==5&&i==5)id=0x80e;
  return (((S.mode==15&&i==0)||(S.mode==16&&i==3)?0x1234U:(S.mode==3&&i==1?0xffffU:0x4243U))<<16)|(id<<4)|(i==0?(S.mode==8?5U:0x2003U):3U);}

 if(S.mode==2&&(off==0xf70||off==0xf9c))return 0;
 if(off==0xf98){if(i==3)S.ramstate_reads++;return i==3&&(S.mode==1||(S.mode==14&&S.ramstate_reads>1))?1U:0x00010000;}
 if(i==3&&off==0){assert(S.mode!=1&&S.mode!=14);S.raminfo_reads++;return S.mode==13?0x100000U:0x91;}
 assert(!"unexpected backplane register");return 0;
}
static uint8_t byte(unsigned fn,uint32_t addr){
 static const uint8_t cis[]={0x20,4,0xd0,2,0x29,0x43,0x22,4,0,64,0,0x32,0xff};
 if(fn==0){if(S.unterminated&&addr>=0x1000)return 0; if(S.wrongvendor&&addr==0x1002)return 0; if(addr==0)return 0x11;if(addr==2)return S.ioen;if(addr==3)return S.notready?0:S.ioen;
  if(addr==7)return S.bus_if;if(addr==8)return 0x12;if(addr==9)return 0;if(addr==10)return S.cisbad?0:0x10;if(addr==11)return 0;
  if(addr==0x109)return 0;if(addr==0x10a)return 0x20;if(addr==0x10b)return S.badf1?0xff:0;
  if(addr==0x2000)return 0x22;if(addr==0x2001)return 42;if(addr==0x2002)return 1;if(addr==0x200e)return 64;if(addr==0x202c)return 255;
  if(addr>=0x1000&&addr<0x1000+sizeof(cis))return cis[addr-0x1000];return 0;}
 if(addr>=0x1000a&&addr<=0x1000c)return S.win[addr-0x1000a];if(addr==0x1000e)return S.clk|0xc0;return 0;
}
static void command(uint32_t v){unsigned cmd=v&63,fn=(S.arg>>28)&7;uint32_t addr=(S.arg>>9)&0x1ffff;S.status=0;S.resp=0;
 if(S.absent){S.status=B(2);return;}
 switch(cmd){case 0:S.status=B(7);return;
 case 5:S.n5++;if(S.badnegotiated&&S.n5>1){S.resp=0x80000000;S.status=B(6);return;}S.resp=S.badocr?0x90000080:0xa0ff8000;S.status=S.r4crc?B(0):B(6);return;
 case 3:S.resp=0x10500;break;case 7:S.resp=0x1e00;break;
 case 52:S.n52++;assert(fn<=1);if(S.arg&B(31)){uint8_t x=S.arg;
  if(fn==0)assert((addr==2&&x==2)||(addr==4&&x==0)||addr==7);
  else assert((addr==0x1000e&&(x==0x28||x==0x21))||(addr>=0x1000a&&addr<=0x1000c));if(fn==0&&addr==7)S.bus_if=x;if(fn==0&&addr==2)S.ioen=x;if(fn==1&&addr==0x1000e)S.clk=x;if(fn==1&&addr>=0x1000a&&addr<=0x1000c)S.win[addr-0x1000a]=x;}S.resp=0x1000|byte(fn,addr);if(S.r5bad)S.resp|=0x100;break;
 case 53:S.n53++;assert(fn==1&&!(S.arg&B(31))&&(S.arg&B(26))&&!(S.arg&B(27))&&(S.arg&511)==4);assert(addr&0x8000);if(S.blockcheck)assert(S.regs[0x2c/4]==((4U<<4)|3U));assert(S.ioen&2);S.data=backplane((((uint32_t)S.win[0]<<8)|((uint32_t)S.win[1]<<16)|((uint32_t)S.win[2]<<24))|(addr&0x7fff));S.left=(S.shortdata||(S.mode==9&&S.n53==2))?4:0;S.status=B(8)|B(21);S.resp=0x1000;
 if((S.mode==10&&S.n53==2)||(S.bridge==12&&S.n53==12))S.resp|=0x100;
 if(S.bridge==10&&S.n53==14)S.ns+=2100000000ULL;
 if(S.bridge==11&&S.n53==12)S.status=0;
 if(S.bridge==13&&S.n53==13)S.left=4;
 if(S.mode==11&&S.n53>=2)S.ns+=1100000000ULL;
 if(S.mode==12&&S.n53>=2)S.status=0;
 break;
 default:assert(!"unexpected command");}
 S.status|=B(6)|B(23);
}
static uint32_t rd(void *p,unsigned off){(void)p;if(!S.stalled&&!(S.mode==12&&S.n53>=2)&&!(S.bridge==11&&S.n53>=12))S.ns+=10000;if(off==0x34)return S.status;if(off==0x14)return S.resp;if(off==0x30)return S.left;if(off==0x80){S.status&=~B(21);return S.data;}return S.regs[off/4];}
static void wr(void *p,unsigned off,uint32_t v){(void)p;if(S.spacing&&S.lastwrite)assert(S.ns-S.lastwrite>=21000);S.lastwrite=S.ns;assert(off!=0x80);S.regs[off/4]=v;if(off==8)S.arg=v;if(off==0xc&&(v&B(10)))command(v);if(off==0x38)S.status&=~v;}
static uint64_t now(void *p){(void)p;return S.ns;}
static int delay(void *p,uint32_t us){(void)p;if(!S.stalled)S.ns+=(uint64_t)us*1000;return !S.stalled;}
static int rpc(void *p,uint32_t cmd,uint32_t *a,uint32_t *b,uint32_t *status){(void)p;S.rpcs++;*status=3;if(S.rpcfail)return -4;if(S.cleanerror&&cmd==30&&*b==0)return -4;if(cmd==58&&*a==66)S.clock_selector=*b;if(cmd==30){assert(*a==11);S.power=*b;}else assert(cmd==37||cmd==50||cmd==51||cmd==58);return 0;}
static void shutdown(void *p,int on){(void)p;S.reset=on;S.shutdowns++;}
static uint32_t gate(void *p,int on){uint32_t old=S.gate;(void)p;S.gate=on?(old|B(7)):(old&~B(7));return old&B(7);}
static uint32_t irq(void *p){(void)p;return 0;}
static struct leo_wifi_io io;static struct leo_wifi_report report;
static void reset(void){memset(&S,0,sizeof(S));S.gate=B(8);io=(struct leo_wifi_io){0,rd,wr,now,delay,rpc,shutdown,gate,irq,100};}
static int probe(void){return leo_wifi_probe(&io,&report);}
int main(int argc,char **argv){
 if(argc>1){reset();if(!strcmp(argv[1],"b0")){S.extended=1;assert(probe()==0);assert(S.core_reads==9&&S.raminfo_reads==1);
 assert(report.inventory_attempted&&report.inventory_result==0&&report.core_count==9);
 assert(report.chip_revision==3&&report.chip_package==9&&report.advertised_cores==9&&report.soc_type==0);
 assert(report.cores[0].revision==35&&report.cores[2].id==0x829&&report.cores[4].id==0x82a);
 assert(report.ram_known&&report.ram_size==294912);return 0;}if(!strcmp(argv[1],"r4")){S.badnegotiated=1;assert(probe()==-8);}else if(!strcmp(argv[1],"f1")){S.badf1=1;assert(probe()==-8);}else if(!strcmp(argv[1],"block")){S.blockcheck=1;assert(probe()==0);}else {S.spacing=1;assert(probe()==0);}return 0;}
 /* A flat-only scan must fail these real-C tests: child base is deliberately
  * beyond the original nine slots; only the first five IDs are hardware data. */
 for(int bridge=1;bridge<=14;bridge++){
  reset();S.extended=1;S.bridge=bridge;if(bridge==9)S.cleanerror=1;
  assert(probe()==0&&report.result==0&&report.stage==11);
  assert(report.inventory_reads<=64&&!S.reset&&S.gate==B(8));
  if(bridge==1||bridge==9){
   assert(report.inventory_result==0&&report.core_count==9);
   assert(report.cores[0].id_high==0x4243900d&&report.cores[1].id==0x812);
   assert(report.cores[2].id==0x82a&&report.cores[3].id==0x80e&&report.cores[4].id==0x830);
   assert(report.cores[5].base==0x18010000U&&report.cores[7].base==0x18012000U);
   assert(report.cores[8].base==0x18005000U&&!report.ram_known&&!S.raminfo_reads);
   assert(report.inventory_reads==20&&S.bridge_reads==2);
   assert((report.cleanup_result!=0)==(bridge==9));
  }else {
   if(bridge==7)assert(report.inventory_result==-14);
   else if(bridge==10){assert(report.inventory_result==-16&&S.child_reads==1);assert(S.regs[0x2c/4]==0);}
   else if(bridge==11)assert(report.inventory_result==-2&&S.n53==12);
   else if(bridge==12)assert(report.inventory_result==-8&&report.cores[4].bridge_valid==0);
   else if(bridge==13)assert(report.inventory_result==-9&&report.cores[4].bridge_valid==1);
   else assert(report.inventory_result==-15);
   if(bridge<7||bridge==8||bridge==11||bridge==12||bridge==13)assert(!S.child_reads);
  }
  if(bridge!=11&&bridge!=12){assert(report.cores[4].bridge_admatch1!=0);assert(report.cores[4].bridge_valid&1U);}
  if(bridge<10){assert(report.cores[4].bridge_valid==3U);}
  {char raw[436];assert(leo_wifi_format_report(raw,sizeof(raw),7,3,&report)>0);assert(strstr(raw,"[4,"));if(bridge==1||bridge==9)assert(strstr(raw,"[4,18010001,00030000,3]"));}
 }
 /* The actual parent back-link must not be scanned as a third bus or
  * charged to the residual three-core budget. No parent re-read allowed. */
 for(int bridge=15;bridge<=21;bridge++){
  reset();S.extended=1;S.bridge=bridge;S.cleanerror=bridge==21;
  assert(probe()==0&&report.result==0&&report.stage==11);
  assert(report.inventory_reads<=64&&!S.reset&&S.gate==B(8));
  assert(S.power==(bridge==21)); /* injected RFTX-off failure remains explicit */
  assert(report.cores[4].bridge_admatch1==0x18010078U&&report.cores[4].bridge_tmhigh==0x40000U);
  assert(report.cores[5].base==0x18010000U&&report.cores[5].id_high==0x42438301U&&report.cores[5].tm_state_low==0x40000U);
  assert(report.cores[5].bridge_valid==3U);
  if(bridge==15||bridge==21){
   assert(report.inventory_result==0&&report.core_count==9&&report.inventory_reads==22);
   assert(report.cores[8].base==0x18013000U&&!report.ram_known&&!S.raminfo_reads);
   assert(S.child_reads==10&&S.bridge_reads==2);
  }else assert(report.inventory_result==-15&&report.core_count==6&&S.child_reads==4);
  assert((report.cleanup_result!=0)==(bridge==21));
 }
 puts("physical reciprocal parent bridge, synthetic remaining cores, hostile links and independent cleanup PASS");
 puts("observed first five IDs, bounded OCP children/count/overlap/depth and independent cleanup PASS");
 reset();assert(probe()==0);assert(report.result==0&&report.chipid==0x05034329&&report.vendor==0x2d0&&report.device==0x4329&&report.cccr==0x11);assert(S.n5==2&&S.n52&&S.n53==13);assert(!S.power&&!S.reset&&S.gate==B(8)&&report.cleanup_result==0);puts("healthy identity and safe cleanup PASS");
 for(int mode=0;mode<=16;mode++){
  reset();S.extended=1;S.mode=mode;assert(probe()==0);
  assert(report.result==0&&report.stage==11&&report.command==53);
  assert(report.inventory_attempted&&report.inventory_reads<=64);
  assert(!S.power&&!S.reset&&S.gate==B(8)&&report.cleanup_result==0);
  if(mode==0){assert(report.inventory_result==0&&report.core_count==9&&report.ram_known&&report.ram_size==294912);
   assert(report.chip_revision==3&&report.chip_package==9&&report.advertised_cores==9&&report.soc_type==0);
   assert(report.cores[0].revision==35&&report.cores[2].id==0x829&&report.cores[4].id==0x82a);}
  else if(mode==1||mode==14){assert(report.inventory_result==0&&report.core_count==9&&!report.ram_known&&!report.ram_coreinfo_valid&&!S.raminfo_reads);}
  else if(mode==6||mode==7||mode==8){assert(report.inventory_result==-14);assert(S.n53<=4);}
  else if(mode==9)assert(report.inventory_result==-9);
  else if(mode==10)assert(report.inventory_result==-8);
  else if(mode==11){assert(report.inventory_result==-16);assert(S.n53<5);}
  else if(mode==12){assert(report.inventory_result==-2);assert(S.n53==2);}
  else {assert(report.inventory_result==-15);if(mode==15||mode==16)assert(!S.raminfo_reads);}
 }
 puts("physical chip fields, synthetic nine cores, no-reset RAM, fail-closed topology and finite errors PASS");
 reset();S.extended=1;S.mode=2;S.cleanerror=1;assert(probe()==0&&report.inventory_result==-15&&report.cleanup_result!=0&&S.reset==0);puts("inventory and cleanup errors retained independently PASS");
 reset();S.badnegotiated=1;assert(probe()==-8);puts("negotiated R4 revalidated PASS");
 reset();S.badf1=1;assert(probe()==-8);puts("F1 CIS pointer bounded PASS");
 reset();S.blockcheck=1;assert(probe()==0);puts("Qualcomm DATACTRL byte-count PASS");
 reset();S.spacing=1;assert(probe()==0);puts("three clock write spacing PASS");
 reset();S.r4crc=1;assert(probe()==0);puts("R4 CRC exception PASS");
 reset();S.absent=1;assert(probe()==-2);assert(report.command==0||report.command==5);assert(!S.power&&!S.reset);puts("no radio PASS");
 reset();S.r5bad=1;assert(probe()==-8);assert(!S.power&&!S.reset);puts("R5 range error PASS");
 reset();S.cisbad=1;assert(probe()==-8);puts("invalid CIS pointer PASS");
 reset();S.unterminated=1;assert(probe()==-8);puts("unterminated CIS bounded PASS");
 reset();S.wrongvendor=1;assert(probe()==-8);puts("wrong vendor rejected PASS");
 reset();S.badocr=1;assert(probe()==-8);puts("incompatible voltage/function count PASS");
 reset();S.notready=1;assert(probe()==-2);puts("F1 not-ready PASS");
 reset();S.shortdata=1;assert(probe()==-9);puts("CMD53 incomplete data PASS");
 reset();S.stalled=1;assert(probe()!=0);puts("stalled timer PASS");
 reset();S.rpcfail=1;assert(probe()==-4);assert(!S.n5&&!S.n52&&!S.n53);puts("power RPC failed PASS");
 reset();S.cleanerror=1;assert(probe()==0);assert(report.cleanup_result!=0&&S.reset==0);puts("cleanup uncertainty reported PASS");
 {char text[436];assert(!leo_wifi_diag_requested(0,1)&&!leo_wifi_diag_requested(1,0)&&!leo_wifi_diag_requested(1,2)&&leo_wifi_diag_requested(1,1));for(unsigned i=0;i<LEO_WIFI_REPORT_PARTS;i++){int n=leo_wifi_format_report(text,sizeof(text),i,3,&report);assert(n>0&&n<436&&strstr(text,"BOOTWIFI"));}assert(leo_wifi_format_report(text,8,0,3,&report)<0);
 memset(&report,0xff,sizeof(report));for(unsigned i=0;i<LEO_WIFI_REPORT_PARTS;i++)assert(leo_wifi_format_report(text,sizeof(text),i,UINT32_MAX,&report)>0);
 assert(leo_wifi_format_report(text,sizeof(text),LEO_WIFI_REPORT_PARTS,3,&report)<0);puts("gating and durable bounded records PASS");}
 return 0;
}
