/* W1C-latched endpoint below the real production F2/CDC implementation.
 * A burst has one indication; ACK does not infer FIFO occupancy. This models
 * the software-drain contract in pinned Linux, not a measured handset IRQ. */
#define WIFI_SESSION_NO_MAIN
#include "session_fixture.c"
#undef main
static unsigned latch_enabled,rx_latch;
static uint8_t tiny_bdc[18]={0x10,0,0,0,2,1,2,3,4,5,2,6,7,8,9,10,0x08,0};
static int latch_read(uint32_t a,uint32_t *v){
 int result=extra_read(a,v);
 if(latch_enabled&&a==0x18002020U)*v=(*v&~0x40U)|(rx_latch?0x40U:0);
 return result;
}
static int latch_write(uint32_t a,uint32_t v){
 if(latch_enabled&&a==0x18002020U&&(v&0x40U))rx_latch=0;
 return extra_write(a,v);
}
static void append_frame(unsigned channel,const uint8_t *payload_bytes,unsigned n){
 unsigned len=12U+n,padded=(len+63U)&~63U;
 if(bf_rx_offset==bf_rx_length)bf_rx_offset=bf_rx_length=0;
 assert(bf_rx_length+padded<=sizeof(bf_receive));
 uint8_t *b=bf_receive+bf_rx_length;memset(b,0,padded);
 b[0]=(uint8_t)len;b[1]=(uint8_t)(len>>8);b[2]=(uint8_t)~len;b[3]=(uint8_t)(~len>>8);
 b[4]=(uint8_t)bf_seq++;b[5]=(uint8_t)channel;b[7]=12;b[9]=64;
 memcpy(b+12,payload_bytes,n);bf_rx_length+=padded;rx_latch=1;
}
static int burst_reply(const uint8_t *b,unsigned len){
 assert(len>=28U&&le(b+12)==262U);
 uint8_t reply[20]={0};store32(reply,262);store32(reply+4,4);store32(reply+8,le(b+20));store32(reply+16,0x12345678U);
 /* Both frames arrive before the first W1C, not two independent interrupts. */
 append_frame(2,tiny_bdc,sizeof(tiny_bdc));append_frame(0,reply,sizeof(reply));return 1;
}
int main(int argc,char **argv){
 assert(argc==2);open_live();assert(leo_wifi_session_enable(live,1)==0);
 rt_extra_read=latch_read;rt_extra_write=latch_write;latch_enabled=1;
 /* Finish any bootstrap drain before starting the isolated burst. */
 assert(leo_wifi_session_poll(live,8,1000000U)==0);
 if(!strcmp(argv[1],"cdc")){
  bf_live_reply=burst_reply;uint8_t b[8]={'u','n','i','t',0};uint32_t n=0;
  int rc=leo_wifi_session_ioctl(live,262,0,b,sizeof(b),&n,2000000U);
  if(rc)fprintf(stderr,"CDC_BURST rc=%d unread=%u latch=%u\n",rc,bf_rx_length-bf_rx_offset,rx_latch);
  assert(rc==0&&n==4U&&le(b)==0x12345678U);
  assert(leo_wifi_session_receive(live,received,sizeof(received),&n)==1&&n==14U&&!memcmp(received,tiny_bdc+4,14));
 }else if(!strcmp(argv[1],"slices")){
  append_frame(2,tiny_bdc,sizeof(tiny_bdc));append_frame(2,tiny_bdc,sizeof(tiny_bdc));
  assert(leo_wifi_session_poll(live,1,1000000U)==1&&!rx_latch);
  int rc=leo_wifi_session_poll(live,1,1000000U);
  if(rc!=1)fprintf(stderr,"RX_CONTINUATION rc=%d unread=%u latch=%u\n",rc,bf_rx_length-bf_rx_offset,rx_latch);
  assert(rc==1&&bf_rx_offset==bf_rx_length);
  unsigned empty=bf_empty_reads;
  assert(leo_wifi_session_poll(live,8,1000000U)==0&&bf_empty_reads==empty+1U);
  empty=bf_empty_reads;
  for(unsigned i=0;i<3;i++)assert(leo_wifi_session_poll(live,8,1000000U)==0);
  assert(bf_empty_reads==empty);
 }else if(!strcmp(argv[1],"truncated")){
  append_frame(2,tiny_bdc,sizeof(tiny_bdc));
  /* Claim100bytes but provide only the first64. The endpoint must reject
   * the continuation rather than supply an empty-header zero buffer. */
  bf_receive[0]=100;bf_receive[1]=0;bf_receive[2]=(uint8_t)~100U;bf_receive[3]=255;
  int rc=leo_wifi_session_poll(live,1,1000000U);assert(rc==1);
 }else if(!strcmp(argv[1],"idle")){
  unsigned empty=bf_empty_reads;
  for(unsigned i=0;i<5;i++)assert(leo_wifi_session_poll(live,8,1000000U)==0);
  assert(bf_empty_reads==empty);
 }else assert(!"unknown RX pending test");
 close_live();return 0;
}
