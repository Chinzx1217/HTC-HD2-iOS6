#define WIFI_BOOT_NO_MAIN
#include "boot_fixture.c"
#include <stdlib.h>
static struct leo_wifi_session *live;
static void *storage;
static uint8_t ethernet[1514],received[1514];
static unsigned eth_tx,seen_set,seen_get;
static void wire_frame(unsigned channel,const uint8_t *bytes,unsigned n){
 unsigned len=12U+n;memset(bf_receive,0,sizeof(bf_receive));
 bf_receive[0]=(uint8_t)len;bf_receive[1]=(uint8_t)(len>>8);bf_receive[2]=(uint8_t)~len;bf_receive[3]=(uint8_t)(~len>>8);
 bf_receive[4]=(uint8_t)bf_seq++;bf_receive[5]=(uint8_t)channel;bf_receive[7]=12;bf_receive[9]=64;
 memcpy(bf_receive+12,bytes,n);bf_rx_length=(len+63U)&~63U;bf_rx_offset=0;
}
static int live_reply(const uint8_t *b,unsigned len){
 if(b[5]==2U){assert(len==1530U&&b[7]==12&&b[12]==0x10&&b[13]==0&&b[14]==0&&b[15]==0);assert(!memcmp(b+16,ethernet,sizeof(ethernet)));eth_tx++;return 1;}
 unsigned req=le(b+20)>>16;if(req<=2U)return 0;
 uint8_t reply[48]={0};uint32_t cmd=le(b+12),flags=le(b+20);assert(!strcmp((const char*)b+28,"unit"));
 store32(reply,cmd);store32(reply+8,flags);store32(reply+12,0);
 if(flags&2U){assert(cmd==263U);seen_set++;store32(reply+4,0);wire_frame(0,reply,16);}
 else {assert(cmd==262U);seen_get++;store32(reply+4,4);reply[16]=0x78;reply[17]=0x56;reply[18]=0x34;reply[19]=0x12;wire_frame(0,reply,20);}
 return 1;
}
static void open_live(void){
 setup_boot();eth_tx=seen_set=seen_get=0;bf_live_reply=live_reply;
 for(unsigned i=0;i<sizeof(ethernet);i++)ethernet[i]=(uint8_t)(i*17U+9U);
 storage=calloc(1,leo_wifi_session_size());assert(storage);
 assert(leo_wifi_session_open(storage,leo_wifi_session_size(),&io,&payload,LEO_WIFI_MAC_LOCAL_CONFIG,&live,&report)==0);
 assert(live&&S.reset==1&&S.power==1&&S.ioen==6U&&S.gate==(B(7)|B(8)));
}
static void close_live(void){assert(leo_wifi_session_close(live,&report)==0);cleaned();unsigned commands=bf_command_count,rpcs=S.rpcs;assert(leo_wifi_session_close(live,&report)==0&&bf_command_count==commands&&S.rpcs==rpcs);assert(S.ioen==2U&&!leo_wifi_session_ready(live,received));free(storage);}
static void poll_ok(unsigned n){int e=leo_wifi_session_poll(live,n,1000000U);if(e>=0){int q=leo_wifi_session_qualify(live,2000000U);if(!q)q=leo_wifi_session_qualify(live,2000000U);if(!q)q=leo_wifi_session_qualify(live,2000000U);if(q<0)e=q;}if(e<0){struct leo_wifi_session_stats st;leo_wifi_session_snapshot(live,&st,&report);fprintf(stderr,"poll=%d fault=%d cmd=%u status=%x addr=%x tx=%u rx=%u\n",e,st.fault,report.command,report.status,report.runtime.address,st.tx_queued,st.rx_queued);}assert(e>=0);}
static void bdc_ethernet(void){uint8_t bytes[1518];bytes[0]=0x10;bytes[1]=0;bytes[2]=0;bytes[3]=0;memcpy(bytes+4,ethernet,sizeof(ethernet));wire_frame(2,bytes,sizeof(bytes));}
#ifdef WIFI_SESSION_NO_MAIN
#define main session_fixture_unused_main
#endif
int main(int argc,char **argv){
 assert(argc==2);
 if(!strcmp(argv[1],"openfail")){
  setup_boot();bf_mode=1;storage=calloc(1,leo_wifi_session_size());assert(storage);live=0;
  assert(leo_wifi_session_open(storage,leo_wifi_session_size(),&io,&payload,LEO_WIFI_MAC_LOCAL_CONFIG,&live,&report)==-2);assert(!live);cleaned();free(storage);return 0;
 }
 open_live();
 if(!strcmp(argv[1],"lifecycle")){
  assert(leo_wifi_session_ready(live,received)&&!memcmp(received,payload.mac,6));
  assert(leo_wifi_session_enqueue(live,ethernet,sizeof(ethernet))<0);assert(leo_wifi_session_enable(live,1)==0);
  close_live();return 0;
 }

 if(!strcmp(argv[1],"ownership")){
  unsigned commands=bf_command_count,rpcs=S.rpcs;struct leo_wifi_session *second=0;
  void *other=calloc(1,leo_wifi_session_size());assert(other);struct leo_wifi_report rejected;
  assert(leo_wifi_session_open(other,leo_wifi_session_size(),&io,&payload,LEO_WIFI_MAC_LOCAL_CONFIG,&second,&rejected)==-21&&!second);
  assert(leo_wifi_probe(&io,&rejected)==-21&&bf_command_count==commands&&S.rpcs==rpcs);
  assert(leo_wifi_session_ready(live,received));free(other);close_live();return 0;
 }
 assert(leo_wifi_session_enable(live,1)==0);
 if(!strcmp(argv[1],"queue")){
  unsigned commands=bf_command_count;uint64_t clock=S.ns;
  for(unsigned i=0;i<4;i++)assert(leo_wifi_session_enqueue(live,ethernet,sizeof(ethernet))==0);
  assert(leo_wifi_session_enqueue(live,ethernet,sizeof(ethernet))==1);assert(bf_command_count==commands&&S.ns==clock);
  poll_ok(4);assert(eth_tx==4);
  assert(leo_wifi_session_enqueue(live,ethernet,sizeof(ethernet))==0);close_live();return 0;
 }
 if(!strcmp(argv[1],"receive")){
  bdc_ethernet();poll_ok(4);uint32_t length=0;
  assert(leo_wifi_session_receive(live,received,13,&length)<0);
  assert(leo_wifi_session_receive(live,received,sizeof(received),&length)==1&&length==1514U&&!memcmp(received,ethernet,length));
  assert(leo_wifi_session_receive(live,received,sizeof(received),&length)==0);close_live();return 0;
 }
 if(!strcmp(argv[1],"cdc")){
  uint8_t buf[32]={0};uint32_t length;memcpy(buf,"unit",5);
  assert(leo_wifi_session_ioctl(live,263,1,buf,sizeof(buf),&length,2000000U)==0&&length==0&&seen_set==1);
  memset(buf,0,sizeof(buf));memcpy(buf,"unit",5);
  assert(leo_wifi_session_ioctl(live,262,0,buf,sizeof(buf),&length,2000000U)==0&&length==4&&seen_get==1);
  assert(le(buf)==0x12345678U);close_live();return 0;
 }
 if(!strcmp(argv[1],"disable")){
  assert(leo_wifi_session_enqueue(live,ethernet,sizeof(ethernet))==0);bdc_ethernet();poll_ok(1);
  unsigned commands=bf_command_count;assert(leo_wifi_session_enable(live,0)==0);assert(bf_command_count==commands);
  uint32_t length=0;assert(leo_wifi_session_receive(live,received,sizeof(received),&length)==0);assert(leo_wifi_session_enqueue(live,ethernet,1514)<0);
  close_live();return 0;
 }
 if(!strcmp(argv[1],"fault")){
  bf_mode=11;assert(leo_wifi_session_enqueue(live,ethernet,1514)==0);assert(leo_wifi_session_poll(live,4,1000000U)<0);
  assert(!leo_wifi_session_ready(live,received)&&leo_wifi_session_enqueue(live,ethernet,1514)<0);close_live();return 0;
 }

 if(!strcmp(argv[1],"longlive")){
  S.ns+=20000000000ULL;for(unsigned i=0;i<50000U;i++)poll_ok(1);assert(leo_wifi_session_ready(live,received));close_live();return 0;
 }
 if(!strcmp(argv[1],"overflow")){
  struct leo_wifi_session_stats stats;uint32_t length;
  for(unsigned i=0;i<5;i++){bdc_ethernet();poll_ok(1);}
  assert(leo_wifi_session_snapshot(live,&stats,&report)==0&&stats.rx_queued==4U&&stats.dropped==1U);
  for(unsigned i=0;i<4;i++)assert(leo_wifi_session_receive(live,received,sizeof(received),&length)==1);
  assert(leo_wifi_session_receive(live,received,sizeof(received),&length)==0);close_live();return 0;
 }
 if(!strcmp(argv[1],"bounds")){
  unsigned commands=bf_command_count;uint32_t length;
  assert(leo_wifi_session_enqueue(live,ethernet,13)<0&&leo_wifi_session_enqueue(live,ethernet,1515)<0);
  assert(leo_wifi_session_poll(live,9,1000)<0&&leo_wifi_session_poll(live,1,0)<0);
  assert(leo_wifi_session_ioctl(live,262,0,ethernet,1501,&length,2000)<0);
  assert(bf_command_count==commands&&leo_wifi_session_ready(live,received));close_live();return 0;
 }
 if(!strcmp(argv[1],"snapshot")){
  struct leo_wifi_report before=report,after;bdc_ethernet();poll_ok(4);leo_wifi_session_snapshot(live,0,&after);
  assert(before.command==after.command&&before.status==after.status&&before.boot.rx_frames==after.boot.rx_frames);
  assert(before.runtime.address==after.runtime.address);close_live();return 0;
 }

 if(!strcmp(argv[1],"event")){
  uint8_t bytes[74]={0};struct leo_wifi_session_stats stats;bytes[0]=0x10;
  bytes[16]=0x88;bytes[17]=0x6c;bytes[18]=0x80;bytes[19]=1;bytes[24]=0x10;bytes[25]=0x18;bytes[27]=1;bytes[29]=1;bytes[31]=1;bytes[35]=16;
  wire_frame(1,bytes,sizeof(bytes));poll_ok(1);leo_wifi_session_snapshot(live,&stats,0);
  assert(stats.raw_link==1U&&stats.link_up==0U);close_live();return 0;
 }
 if(!strcmp(argv[1],"malformed")){
  uint8_t bytes[18]={0};uint32_t length;struct leo_wifi_session_stats stats;
  bytes[0]=0x20;wire_frame(2,bytes,sizeof(bytes));poll_ok(1);
  assert(leo_wifi_session_receive(live,received,sizeof(received),&length)==0);
  leo_wifi_session_snapshot(live,&stats,0);assert(stats.dropped==1U&&!stats.fault);close_live();return 0;
 }
 assert(!"unknown session test");return 1;
}
