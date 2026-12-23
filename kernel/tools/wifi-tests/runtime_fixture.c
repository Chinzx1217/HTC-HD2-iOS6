/* Real production SDCC driver under synthetic controller/core semantics.
 * No topology, RAM or MAC in this fixture is hardware evidence. */
#define main inventory_fixture_main
#include "sdio_fixture.c"
#undef main
static uint32_t states[9],initiator[9],high[9];
static int rt_allow_release;
static int (*rt_extra_read)(uint32_t,uint32_t *);
static int (*rt_extra_write)(uint32_t,uint32_t);
static unsigned rt_words,rt_at,rt_write,rt_active,rt_count,rt_core_writes,rt_fault,rt_busy,rt_flip,rt_stall;
static uint32_t rt_address,rt_buffer[128];
static uint8_t ram[294912],image[238296];
static unsigned rt_ram_writes,rt_badread,rt_nvpad,rt_badtoken,rt_shorttx,rt_dirtytx,rt_earlyend,rt_ramflip,rt_deadline,rt_stopfail,rt_noempty;
static struct leo_wifi_firmware payload;
static const uint8_t boardvars[]="sromrev=3\0macaddr=02:00:00:00:00:01\0";
static uint32_t rt_bp_read(uint32_t a){
 unsigned index=(a-0x18000000U)/0x1000U,off=a&0xfffU;
 uint32_t extra;if(rt_extra_read&&rt_extra_read(a,&extra))return extra;
 if(a<sizeof(ram)){uint32_t v=0;assert(a+4U<=sizeof(ram));for(unsigned i=0;i<4;i++)v|=(uint32_t)ram[a+i]<<(i*8);if(rt_badread&&rt_ram_writes&&a==0x8000U)v^=1U;if(rt_badtoken&&a==294908U&&rt_ram_writes>5U)v^=1U;return v;}
 assert(a>=0x18000000U&&index<9);
 if(off==0xf98U){if((rt_flip||(rt_ramflip&&rt_ram_writes>1U))&&index==4&&rt_core_writes)states[4]=0x10000U;return states[index];}
 if(off==0xf9cU)return high[index]|(rt_busy==1U?4U:0);
 if(index==3U&&off==0){assert(states[3]==0x10000U);return 0x91U;}
 if(off==0xff8U)return 0x80U;
 if(off==0xf90U)return initiator[index]|(rt_busy==2U?0x01800000U:0);
 return backplane(a);
}
static void rt_bp_write(uint32_t a,uint32_t v){
 unsigned index=(a-0x18000000U)/0x1000U,off=a&0xfffU;
 if(rt_extra_write&&rt_extra_write(a,v))return;
 if(a<sizeof(ram)){assert(a+4U<=sizeof(ram)&&((states[4]&1U)||rt_ramflip)&&states[3]==0x10000U);for(unsigned i=0;i<4;i++)ram[a+i]=(uint8_t)(v>>(i*8));rt_ram_writes++;if(rt_ramflip&&rt_ram_writes>1U)states[4]=0x10000U;return;}
 assert(a>=0x18000000U&&index<9&&(index==3||index==4));
 assert(off==0xf98U||off==0xf9cU||off==0xf90U);rt_core_writes++;
 if(off==0xf98U)states[index]=v;
 if(off==0xf9cU)high[index]=v;
 if(off==0xf90U)initiator[index]=v;
 /* ARM is only disabled, never released to run any firmware. */
 if(index==4&&off==0xf98U)assert(rt_allow_release||v&1U || v==0x10002U);
}
static uint32_t rt_rd(void *p,unsigned off){
 if(!rt_active)return rd(p,off);
 if(!rt_stall)S.ns+=10000;
 if(off==0x34)return S.status;
 if(off==0x14)return S.resp;
 if(off==0x30)return (rt_words-rt_at)*4U+((rt_shorttx&&rt_write&&rt_address<sizeof(ram))?4U:0);
 if(off==0x80){uint32_t value;assert(!rt_write&&rt_at<rt_words);value=rt_buffer[rt_at++];
  if(rt_at==rt_words)S.status=(S.status&~B(21))|B(8);return value;}
 return S.regs[off/4];
}
static void rt_wr(void *p,unsigned off,uint32_t v){
 if(off==0x80){assert(rt_active&&rt_write&&rt_at<rt_words);rt_bp_write(rt_address+rt_at*4U,v);rt_at++;
  if(rt_earlyend||rt_at==rt_words)S.status=(S.status&~B(14))|B(8)|B(18)|(rt_dirtytx?B(20):0);if(rt_noempty&&rt_address==64U&&rt_at==rt_words)S.status=B(6)|B(8)|B(10);return;}
 if(off==0xc&&(v&B(10))&&(v&63U)==53U){
  uint32_t arg=S.arg,address=(arg>>9)&0x1ffffU;unsigned fn=(arg>>28)&7U;
  assert(fn==1U&&(arg&B(26))&&!(arg&B(27))&&(address&0x8000U));
  rt_count++;if(rt_deadline&&rt_count==200U)S.ns+=121000000000ULL;rt_active=1;rt_write=(arg>>31)&1U;rt_words=(arg&511U)/4U;rt_at=0;
  assert(rt_words&&rt_words<=16U&&S.regs[0x28/4]==rt_words*4U);
  rt_address=((uint32_t)S.win[0]<<8)|((uint32_t)S.win[1]<<16)|((uint32_t)S.win[2]<<24)|(address&0x7fffU);
  assert(S.regs[0x2c/4]==((rt_words*4U<<4)|1U|(rt_write?0U:2U)));
  S.status=B(6)|B(23)|(rt_write?B(14):B(21));S.resp=0x1000U;
  if(rt_fault&&rt_count==rt_fault)S.resp|=0x100U;
  if(rt_stall&&rt_count>20U)S.status=0;
  if(!rt_write)for(unsigned i=0;i<rt_words;i++)rt_buffer[i]=rt_bp_read(rt_address+i*4U);
  return;
 }
 if(off==0x2c&&v==0){rt_active=0;S.status&=~(B(21)|B(14)|B(8));}
 wr(p,off,v);
}
static int rt_delay(void *p,uint32_t us){if(rt_stopfail&&rt_at==rt_words&&rt_core_writes&&rt_active==0U)return 0;if(rt_stall&&rt_count>20U)return 1;return delay(p,us);}
static uint64_t rt_now(void *p){(void)p;return S.ns;}
static void runtime_setup(void){
 reset();rt_allow_release=0;rt_extra_read=0;rt_extra_write=0;S.extended=1;S.mode=1;io.read=rt_rd;io.write=rt_wr;io.delay_us=rt_delay;io.now_ns=rt_now;
 for(unsigned i=0;i<9;i++){states[i]=i==3?1U:0x10000U;initiator[i]=0;high[i]=0;}
 rt_at=rt_words=rt_write=rt_active=rt_count=rt_core_writes=rt_fault=rt_busy=rt_flip=rt_stall=0;
 rt_ram_writes=rt_badread=rt_nvpad=rt_badtoken=rt_shorttx=rt_dirtytx=rt_earlyend=rt_ramflip=rt_deadline=rt_stopfail=rt_noempty=0;
 memset(ram,0xa5,sizeof(ram));for(unsigned i=0;i<sizeof(image);i++)image[i]=(uint8_t)(i*29U+3U);
 payload=(struct leo_wifi_firmware){image,boardvars,sizeof(image),sizeof(boardvars),{2,0,0,0,0,1}};
}
static void cleaned(void){assert(S.reset==0&&(!S.power||S.cleanerror)&&S.gate==B(8)&&S.regs[0x2c/4]==0);}

#ifndef WIFI_RUNTIME_NO_MAIN
int main(int argc,char **argv){
 assert(argc==2);runtime_setup();
 if(!strcmp(argv[1],"prepare")){
  assert(leo_wifi_prepare_probe(&io,&report)==0);cleaned();
  assert(report.runtime.attempted&&report.runtime.result==0&&report.runtime.ram_size==294912U);
  assert(report.runtime.arm_state==3U&&report.runtime.ram_state==0x10000U);
  assert(report.runtime.ram_coreinfo_valid&&report.runtime.ram_coreinfo==0x91U);
  assert(!report.ram_known&&!report.ram_coreinfo_valid&&report.cores[3].tm_state_low==1U);
  assert(rt_core_writes>0&&rt_core_writes<20&&states[4]==3U&&states[3]==0x10000U);
  puts("real SDCC writes disable ARM and reset SOCRAM; measured RAM; bounded cleanup PASS");return 0;
 }
 if(!strcmp(argv[1],"default")){
  assert(leo_wifi_probe(&io,&report)==0);cleaned();assert(!rt_core_writes&&!report.runtime.attempted);return 0;
 }

 if(!strcmp(argv[1],"heldreset")){
  states[4]=1U;assert(leo_wifi_prepare_probe(&io,&report)==0);cleaned();
  assert(report.runtime.attempted&&report.runtime.result==0&&report.runtime.arm_state==1U&&report.runtime.ram_size==294912U);
  assert(states[4]==1U&&states[3]==0x10000U);return 0;
 }
 if(!strcmp(argv[1],"initiatorbusy")){
  rt_busy=2;assert(leo_wifi_prepare_probe(&io,&report)==0);cleaned();
  assert(report.runtime.attempted&&report.runtime.result==-2&&states[3]==1U&&states[4]==0x10002U);return 0;
 }
 if(!strcmp(argv[1],"incomplete")){
  S.mode=4;assert(leo_wifi_prepare_probe(&io,&report)==0);cleaned();
  assert(report.inventory_result<0&&!rt_core_writes&&!report.runtime.attempted);return 0;
 }
 if(!strcmp(argv[1],"busy")){
  rt_busy=1;assert(leo_wifi_prepare_probe(&io,&report)==0);cleaned();
  assert(report.runtime.attempted&&report.runtime.result<0&&rt_core_writes==1U&&states[3]==1U);return 0;
 }
 if(!strcmp(argv[1],"flip")){
  rt_flip=1;assert(leo_wifi_prepare_probe(&io,&report)==0);cleaned();
  assert(report.runtime.attempted&&report.runtime.result<0&&states[3]==1U);return 0;
 }
 if(!strcmp(argv[1],"faults")){
  for(unsigned fault=20;fault<85;fault++){
   runtime_setup();rt_fault=fault;assert(leo_wifi_prepare_probe(&io,&report)==0);cleaned();
   if(rt_count>=fault)assert(report.runtime.result<0||report.inventory_result<0);
   assert(rt_core_writes<25U);
  }return 0;
 }
 if(!strcmp(argv[1],"stalled")){
  rt_stall=1;assert(leo_wifi_prepare_probe(&io,&report)==0);cleaned();assert(report.runtime.result<0||report.inventory_result<0);return 0;
 }

 if(!strcmp(argv[1],"dataend-no-empty")){
  /* Physical failure tuple: offset0x40,DATAEND|DATABLOCKEND|CMDRESPEND,
   * every byte submitted, DATACNT0, no TXDATAAVLBL. TXFIFOEMPTY is a PIO
   * refill hint, not an additional transfer-complete requirement in Linux. */
  rt_noempty=1;assert(leo_wifi_download_probe(&io,&payload,&report)==0);cleaned();
  if(report.runtime.result){fprintf(stderr,"complete byte-count transfer incorrectly rejected result%d offset%x status%x verified%u\n",report.runtime.result,report.runtime.address,report.runtime.status,report.runtime.firmware_verified);return 1;}
  assert(report.runtime.firmware_verified==sizeof(image)&&report.runtime.nvram_verified==40U&&report.runtime.token_verified);
  assert(!memcmp(image,ram,sizeof(image)));return 0;
 }
 if(!strcmp(argv[1],"download")){
  assert(leo_wifi_download_probe(&io,&payload,&report)==0);cleaned();
  assert(report.runtime.result==0&&report.runtime.firmware_verified==238296U&&report.runtime.nvram_verified==40U);
  assert(report.runtime.token_invalidated&&report.runtime.token_verified&&rt_ram_writes>1000U);
  assert(!memcmp(image,ram,sizeof(image))&&!memcmp(boardvars,ram+294868U,sizeof(boardvars)));
  assert(ram[294905]==0&&ram[294906]==0&&ram[294907]==0);
  assert(ram[294908]==10&&ram[294909]==0&&ram[294910]==0xf5&&ram[294911]==0xff);
  assert(states[4]==3U&&states[3]==0x10000U);return 0;
 }
 if(!strcmp(argv[1],"badpayload")){
  payload.mac[5]=2;assert(leo_wifi_download_probe(&io,&payload,&report)==0);cleaned();
  assert(report.runtime.result<0&&!rt_ram_writes&&!report.runtime.token_verified);return 0;
 }

 if(!strcmp(argv[1],"downloadfaults")){
  assert(leo_wifi_download_probe(&io,&payload,&report)==0);unsigned total=rt_count;
  for(unsigned fault=60;fault<=total;fault+=997U){
   runtime_setup();rt_fault=fault;S.cleanerror=(fault==60U);assert(leo_wifi_download_probe(&io,&payload,&report)==0);cleaned();
   assert(rt_count>=fault&&report.runtime.result<0&&!report.runtime.token_verified);
   if(fault==60U)assert(report.cleanup_result==-4);
  }return 0;
 }
 if(!strcmp(argv[1],"deadline")){
  rt_deadline=1;assert(leo_wifi_download_probe(&io,&payload,&report)==0);cleaned();
  assert(report.runtime.result==-16&&!report.runtime.token_verified&&rt_count==200U);return 0;
 }
 if(!strcmp(argv[1],"stopfail")){
  rt_stopfail=1;assert(leo_wifi_prepare_probe(&io,&report)==0);cleaned();
  assert(report.runtime.result<0&&report.runtime.cleanup_result==-11&&report.cleanup_result==-11);return 0;
 }
 if(!strcmp(argv[1],"readback"))rt_badread=1;
 else if(!strcmp(argv[1],"token"))rt_badtoken=1;
 else if(!strcmp(argv[1],"shorttx"))rt_shorttx=1;
 else if(!strcmp(argv[1],"dirtytx"))rt_dirtytx=1;
 else if(!strcmp(argv[1],"earlyend"))rt_earlyend=1;
 else if(!strcmp(argv[1],"ramflip"))rt_ramflip=1;
 else {assert(!"unknown runtime case");return 1;}
 assert(leo_wifi_download_probe(&io,&payload,&report)==0);cleaned();
 assert(report.runtime.result<0&&!report.runtime.token_verified);
 if(rt_badread)assert(report.runtime.firmware_verified<=0x8000U&&ram[294908]==0&&ram[294909]==0&&ram[294910]==0&&ram[294911]==0);
 return 0;
}

#endif
