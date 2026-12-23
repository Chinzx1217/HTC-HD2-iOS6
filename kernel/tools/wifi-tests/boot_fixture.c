/* Synthetic firmware endpoint below real production SDCC/F2/CDC code. */
#define WIFI_RUNTIME_NO_MAIN
#include "runtime_fixture.c"
#include <stdlib.h>
static unsigned bf_active,bf_write,bf_words,bf_at,bf_phase,bf_tx,bf_rx,bf_credit,bf_acked,bf_abort;
static unsigned bf_mode,bf_seq,bf_mailbox_read,bf_clock_writes,bf_cap,bf_command_count,bf_fault;
static uint32_t bf_buf[128],bf_sdio[32];
static uint8_t bf_receive[2048],bf_send[2048];
static int (*bf_live_reply)(const uint8_t *,unsigned);
static unsigned bf_rx_length,bf_rx_offset,bf_tx_offset,bf_empty_reads,bf_rx_frame_left;
static uint32_t le(const uint8_t *b){return b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);}
static void store32(uint8_t *b,uint32_t v){for(unsigned i=0;i<4;i++)b[i]=(uint8_t)(v>>(i*8));}
static void frame(unsigned kind,unsigned req){
 unsigned len=12;memset(bf_receive,0,sizeof(bf_receive));
 bf_receive[4]=(uint8_t)bf_seq++;bf_receive[5]=kind==0?1:0;bf_receive[7]=12;bf_receive[9]=(uint8_t)(bf_mode==9?255U:bf_tx+4U);
 if(kind){
  const char *ver="wl0: synthetic fixture version 4.218.TEST";unsigned n=kind==1?(unsigned)strlen(ver)+1U:(bf_mode==23?32U:6U);
  len=28+n;store32(bf_receive+12,262);store32(bf_receive+16,n);store32(bf_receive+20,(req<<16)|(bf_mode==5?1U:0));
  store32(bf_receive+24,bf_mode==5?0xfffffffeU:0);
  if(kind==1)memcpy(bf_receive+28,ver,n);else memcpy(bf_receive+28,payload.mac,6);
  if(kind==2&&bf_mode==6)bf_receive[33]^=1U;
  if(bf_mode==4)store32(bf_receive+20,(req+1U)<<16);
  if(bf_mode==10)store32(bf_receive+16,0x10000U);
 }
 bf_receive[0]=(uint8_t)len;bf_receive[1]=(uint8_t)(len>>8);bf_receive[2]=(uint8_t)~len;bf_receive[3]=(uint8_t)(~len>>8);
 if(bf_mode==7)bf_receive[2]^=1U;
 if(bf_mode==8)bf_receive[7]=2;
 if(bf_mode==13&&kind)bf_receive[4]++;
 if(bf_mode==14){unsigned bad=2050U;bf_receive[0]=(uint8_t)bad;bf_receive[1]=(uint8_t)(bad>>8);bf_receive[2]=(uint8_t)~bad;bf_receive[3]=(uint8_t)(~bad>>8);}
 if(bf_mode==15&&kind==1)bf_receive[len-1U]='X';
 bf_rx_length=(len+63U)&~63U;bf_rx_offset=0;
}
static int extra_read(uint32_t a,uint32_t *v){
 if(a>=0x18002000U&&a<=0x1800207cU){unsigned off=a-0x18002000U;
  if(off==0x20){*v=((bf_phase>=2&&!bf_acked)?0x80U:0)|((bf_credit||bf_rx_offset<bf_rx_length)?0x40U:0)|(bf_mode==22?0x10U:0);return 1;}
  if(off==0x4c){bf_mailbox_read++;*v=bf_mode==21?0U:((bf_mode==3?5U:4U)<<16|0xaU);return 1;}
  *v=bf_sdio[off/4];return 1;
 }return 0;
}
static int extra_write(uint32_t a,uint32_t v){
 if(a>=0x18002000U&&a<=0x1800207cU){unsigned off=a-0x18002000U;assert(off==0x20||off==0x24||off==0x40||off==0x48);bf_sdio[off/4]=v;
  if(off==0x48)assert(v==0x40000U);
  if(off==0x40){assert(v==2U);bf_acked=1;}
  return 1;
 }
 if(a==0x18004f98U&&v==0x10000U){assert(ram[294908]==10U&&ram[294910]==0xf5U);bf_phase=1;}
 return 0;
}
static uint32_t boot_rd(void *p,unsigned off){
 if(off==0x14&&bf_fault&&bf_fault==bf_command_count)return S.resp|0x100U;
 if(!bf_active)return rt_rd(p,off);
 if(bf_mode!=16)S.ns+=10000;
 if(off==0x34)return S.status;
 if(off==0x14)return S.resp;
 if(off==0x30)return (bf_words-bf_at)*4U;
 if(off==0x80){uint32_t v;assert(!bf_write&&bf_at<bf_words);v=bf_buf[bf_at++];
  if(bf_at==bf_words)S.status=(S.status&~B(21))|B(8);return v;}
 return S.regs[off/4];
}
static void boot_wr(void *p,unsigned off,uint32_t v){
 if(off==0xc&&(v&B(10))&&((v&63U)==52U||(v&63U)==53U)&&bf_cap)bf_command_count++;
 if(off==0x80&&bf_active){assert(bf_write&&bf_at<bf_words);store32(bf_send+bf_tx_offset,v);bf_tx_offset+=4;bf_at++;
  if(bf_at==bf_words){S.status=(S.status&~B(14))|B(8)|B(18);
   unsigned logical=bf_send[0]|((unsigned)bf_send[1]<<8);
   if(bf_tx_offset>=((logical+63U)&~63U)){
    if(bf_live_reply&&bf_live_reply(bf_send,logical)){bf_tx_offset=0;return;}
    assert(logical>=28U&&le(bf_send+12)==262U&&!(le(bf_send+20)&2U));
    unsigned req=le(bf_send+20)>>16;assert(req==bf_tx+1U);assert(bf_send[5]==0&&bf_send[7]==12);
    assert(bf_send[4]==(bf_tx?0U:255U));
    if(!bf_tx)assert(!strcmp((char*)bf_send+28,"ver"));else assert(!strcmp((char*)bf_send+28,"cur_etheraddr"));
    bf_tx++;bf_tx_offset=0;frame(bf_tx,req);
   }
  }return;
 }
 if(off==0xc&&(v&B(10))&&(v&63U)==52U){
  unsigned fn=(S.arg>>28)&7U;uint32_t addr=(S.arg>>9)&0x1ffffU;int write=(S.arg>>31)&1U;uint8_t x=(uint8_t)S.arg,value=0;int handled=0;
  if(fn==0&&addr>=0x209U&&addr<=0x20bU){value=addr==0x209U?0:(addr==0x20aU?0x30:0);handled=1;bf_cap++;}
  if(fn==0&&addr>=0x3000U&&addr<=0x302cU){handled=1;if(addr==0x3000)value=0x22;if(addr==0x3001)value=42;if(addr==0x3002)value=1;if(addr==0x300e)value=bf_mode==19?64U:(bf_mode==20?32U:0U);if(addr==0x300f)value=(bf_mode==19||bf_mode==20)?0U:2U;if(addr==0x302c)value=255;}
  if(fn==0&&addr==2U&&write&&x==6U){assert(bf_phase==1&&bf_clock_writes);S.ioen=x;bf_phase=2;bf_credit=1;frame(0,0);if(bf_mode==12){bf_credit=0;bf_rx_length=0;}handled=1;}
  if(fn==0&&addr==3U&&bf_phase>=2U){value=bf_mode==2?2U:6U;handled=1;}
  if(fn==1&&addr==0x1000eU&&bf_phase){if(write){S.clk=x;bf_clock_writes++;if(bf_mode==17&&x==0x10U)S.ns+=16000000000ULL;}value=S.clk|(bf_mode==1?0x40U:0xc0U);handled=1;}
  if(fn==1&&addr==0x10008U){if(write)assert(x==8U);handled=1;}
  if(fn==0&&addr==6U&&write){assert(x==2U);bf_abort++;handled=1;}
  if(fn==1&&addr==0x1000dU&&write){assert(x==1U||x==2U);handled=1;}
  if(fn==0&&addr==2U&&write&&x==2U&&bf_phase==2U&&bf_mode==18){S.ioen=2;S.resp=0x1100U;S.status=B(6)|B(23);return;}
  if(handled){S.resp=0x1000U|value;S.status=B(6)|B(23);return;}
 }
 if(off==0xc&&(v&B(10))&&(v&63U)==53U&&((S.arg>>28)&7U)==2U){
  assert(bf_phase==2U&&(S.ioen&4U)&&!(S.arg&B(26))&&!(S.arg&B(27))&&((S.arg>>9)&0x1ffffU)==0x8000U);
  bf_write=(S.arg>>31)&1U;bf_words=(S.arg&511U)/4U;bf_at=0;bf_active=1;assert(bf_words&&bf_words<=112U);
  if(!bf_write){
   assert(bf_rx_offset<=bf_rx_length);
   if(bf_rx_offset==bf_rx_length){
    /* SDPCM hardware header zero is the documented no-more-frames result.
     * Only a fresh 64-byte header read may return it; never mask a partial
     * frame overread or count this terminator as a received frame. */
    if(bf_rx_frame_left){fprintf(stderr,"F2_TRUNCATED_FRAME remaining=%u\n",bf_rx_frame_left);abort();}
    assert(bf_words==16U);memset(bf_buf,0,bf_words*4U);bf_empty_reads++;
   }else{
    if(!bf_rx_frame_left){
     assert(bf_rx_length-bf_rx_offset>=4U);
     unsigned declared=bf_receive[bf_rx_offset]|((unsigned)bf_receive[bf_rx_offset+1U]<<8);
     bf_rx_frame_left=(declared+63U)&~63U;
    }
    assert(bf_words*4U<=bf_rx_frame_left);bf_rx_frame_left-=bf_words*4U;
    if(bf_credit){bf_credit=0;bf_rx++;}else if(bf_rx_offset==0U)bf_rx++;
    assert(bf_rx_offset+bf_words*4U<=bf_rx_length);
    for(unsigned i=0;i<bf_words;i++)bf_buf[i]=le(bf_receive+bf_rx_offset+i*4U);bf_rx_offset+=bf_words*4U;
   }
  }
  S.status=B(6)|B(23)|(bf_write?B(14):B(21));S.resp=0x1000U;
  if(bf_mode==11)S.resp|=0x100U;
  if(bf_mode==16)S.status=0;
  return;
 }
 if(off==0x2c&&v==0)bf_active=0;
 rt_wr(p,off,v);
}
static int boot_delay(void *p,uint32_t us){if(bf_mode==16&&bf_phase>=2U)return 1;return rt_delay(p,us);}
static void setup_boot(void){
 runtime_setup();bf_live_reply=0;rt_allow_release=1;rt_extra_read=extra_read;rt_extra_write=extra_write;io.read=boot_rd;io.write=boot_wr;io.delay_us=boot_delay;
 bf_active=bf_write=bf_words=bf_at=bf_phase=bf_tx=bf_rx=bf_credit=bf_acked=bf_abort=0;bf_mode=bf_seq=bf_mailbox_read=bf_clock_writes=bf_cap=bf_command_count=bf_fault=0;
 bf_rx_length=bf_rx_offset=bf_tx_offset=bf_empty_reads=bf_rx_frame_left=0;memset(bf_sdio,0,sizeof(bf_sdio));
}
#ifndef WIFI_BOOT_NO_MAIN
int main(int argc,char **argv){
 assert(argc==2);setup_boot();
 if(!strcmp(argv[1],"policy")){
  assert(leo_wifi_boot_probe(&io,&payload,LEO_WIFI_MAC_FACTORY_SOURCE,&report)<0);assert(!S.rpcs&&!bf_phase);
  assert(leo_wifi_boot_probe(&io,&payload,0,&report)<0&&!S.rpcs);
  assert(leo_wifi_boot_probe(&io,&payload,3,&report)<0&&!S.rpcs);
  payload.mac[0]=0;assert(leo_wifi_boot_probe(&io,&payload,LEO_WIFI_MAC_LOCAL_CONFIG,&report)<0&&!S.rpcs);
  payload.mac[0]=3;assert(leo_wifi_boot_probe(&io,&payload,LEO_WIFI_MAC_LOCAL_CONFIG,&report)<0&&!S.rpcs);return 0;
 }
 if(!strcmp(argv[1],"bootstrap"))bf_mode=12;
 if(!strcmp(argv[1],"smallcap"))bf_mode=19;
 if(!strcmp(argv[1],"cleanup"))bf_mode=18;
 if(!strcmp(argv[1],"macbuffer"))bf_mode=23;
 if(!strcmp(argv[1],"success")||!strcmp(argv[1],"bootstrap")||!strcmp(argv[1],"smallcap")||!strcmp(argv[1],"cleanup")||!strcmp(argv[1],"macbuffer")){
  assert(leo_wifi_boot_probe(&io,&payload,LEO_WIFI_MAC_LOCAL_CONFIG,&report)==0);cleaned();
  assert(report.runtime.token_verified&&report.boot.result==0&&report.boot.arm_released&&report.boot.f2_ready);
  assert(report.boot.version_valid&&report.boot.mac_valid&&report.boot.mac_policy==2U);
  assert(!strcmp(report.boot.version,"wl0: synthetic fixture version 4.218.TEST")&&!memcmp(report.boot.mac,payload.mac,6));
  assert(bf_tx==2U&&bf_mailbox_read&&bf_acked&&bf_cap&&S.ioen==2U);
  assert(report.boot.cleanup_result==(bf_mode==18?-8:0)&&report.cleanup_result==(bf_mode==18?-8:0));return 0;
 }

 if(!strcmp(argv[1],"faults")){
  assert(leo_wifi_boot_probe(&io,&payload,LEO_WIFI_MAC_LOCAL_CONFIG,&report)==0);unsigned total=bf_command_count;
  for(unsigned fault=1;fault<=total;fault+=7U){
   setup_boot();bf_fault=fault;assert(leo_wifi_boot_probe(&io,&payload,LEO_WIFI_MAC_LOCAL_CONFIG,&report)==0);cleaned();
   assert(bf_command_count>=fault&&(report.boot.result<0||report.cleanup_result<0));
  }return 0;
 }
 if(!strcmp(argv[1],"sequence"))bf_mode=13;
 if(!strcmp(argv[1],"oversize"))bf_mode=14;
 if(!strcmp(argv[1],"nonul"))bf_mode=15;
 if(!strcmp(argv[1],"stalled"))bf_mode=16;
 if(!strcmp(argv[1],"deadline"))bf_mode=17;
 if(!strcmp(argv[1],"badcap"))bf_mode=20;
 if(!strcmp(argv[1],"noprotocol"))bf_mode=21;
 if(!strcmp(argv[1],"flow"))bf_mode=22;
 const char *names[]={"ht","f2","protocol","request","cdcerror","mac","header","offset","credit","length","r5"};
 for(unsigned i=0;i<11;i++)if(!strcmp(argv[1],names[i]))bf_mode=i+1U;
 assert(bf_mode);assert(leo_wifi_boot_probe(&io,&payload,LEO_WIFI_MAC_LOCAL_CONFIG,&report)==0);cleaned();
 assert(report.boot.attempted&&report.boot.result<0&&!(report.boot.version_valid&&report.boot.mac_valid)&&S.ioen==2U);
 if(bf_mode==9||bf_mode==21||bf_mode==22)assert(bf_tx==0);
 if(bf_mode==20)assert(!bf_phase&&!report.boot.arm_release_attempted);
 if(bf_mode==17)assert(report.boot.result==-16);
 return 0;
}

#endif
